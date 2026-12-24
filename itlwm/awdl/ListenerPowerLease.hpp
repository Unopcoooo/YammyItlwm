// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SharedMacRetirement.hpp"
namespace ItlP2p {
// Gate-owned device policy override. Unknown firmware state survives until physical stop.
class ListenerPowerLease {
public:
    enum State : uint32_t { Free, Applying, Active, RestoreReady, Restoring, Uncertain };
private:
    SharedMacResources::Ticket ticket;
    State state=Free;
    uint16_t requested=0;
public:
    uint64_t deferred=0;
    State status() const {return state;}
    bool held() const {return state!=Free;}
    bool owns(const SharedMacResources::Ticket &t) const {
        return held() && t.valid() && t.serial==ticket.serial && t.generation==ticket.generation && t.dmaEpoch==ticket.dmaEpoch;
    }
    bool ready(const SharedMacResources::Ticket &t) const {return owns(t) && state==Active;}
    bool acquire(const SharedMacResources::Ticket &t) {
        if(held() || !t.valid() || !t.separate || (t.role!=2 && t.role!=6))return false;
        ticket=t;state=Applying;requested=0;return true;
    }
    bool deferPolicy() {if(!held())return false;if(deferred!=UINT64_MAX)++deferred;return true;}
    bool permits(const SharedMacResources::Ticket &t,uint16_t flags) const {
        return owns(t) && (state==Applying || state==Restoring) && flags==requested;
    }
    void applied(const SharedMacResources::Ticket &t,SharedReply reply) {
        if(!owns(t) || state!=Applying)return;
        state=reply==SharedReply::Accepted?Active:reply==SharedReply::NotSubmitted?Free:Uncertain;
    }
    bool beginRestore(const SharedMacResources::Ticket &t,uint16_t flags) {
        if(!owns(t) || (state!=Active && state!=RestoreReady))return false;
        requested=flags;state=Restoring;return true;
    }
    SharedReply restored(const SharedMacResources::Ticket &t,SharedReply reply,uint16_t currentPolicy) {
        if(!owns(t) || state!=Restoring)return SharedReply::Unknown;
        if(reply==SharedReply::Unknown){state=Uncertain;return reply;}
        if(reply==SharedReply::Accepted && currentPolicy==requested){state=Free;return reply;}
        state=RestoreReady;return SharedReply::NotSubmitted;
    }
    void hardwareStopped(uint64_t newDma) {if(held() && newDma>ticket.dmaEpoch)state=Free;}
};
template<class Record> bool listenerSimpleReply(const Record &r,const SharedMacResources::Ticket &t,uint32_t command,size_t length) {
    if(r.command!=command || r.length!=length || r.flags ||
       r.nativeError || r.responseCount!=1 || r.slot==Invalid || r.queue==Invalid ||
       r.generationBefore!=t.generation || r.generationAfter!=t.generation ||
       r.dmaBefore!=t.dmaEpoch || r.dmaAfter!=t.dmaEpoch || r.responseCopied!=r.responseLength ||
       (r.responseCopied!=sizeof(iwm_rx_packet) && r.responseCopied!=sizeof(iwm_rx_packet)+4))return false;
    const auto p=reinterpret_cast<const iwm_rx_packet*>(r.response);
    if(p->hdr.flags || p->hdr.code!=command || p->hdr.idx!=r.slot || p->hdr.qid!=r.queue ||
       iwm_rx_packet_payload_len(p)!=r.responseCopied-sizeof(iwm_rx_packet))return false;
    // Native synchronous completion; an optional generic four-byte trailer must be zero.
    for(unsigned i=sizeof(iwm_rx_packet);i<r.responseCopied;++i)if(r.response[i])return false;
    return true;
}
template<class Record> bool listenerPowerReply(const Record &r,const SharedMacResources::Ticket &t) {
    return listenerSimpleReply(r,t,IWM_POWER_TABLE_CMD,sizeof(iwm_device_power_cmd));
}

}
