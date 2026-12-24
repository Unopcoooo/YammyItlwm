// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SharedMacResources.hpp"
#include "NativeSyncProfile.hpp"
namespace ItlP2p {
// Legacy TIME_EVENT_CMD v2, distinct from AUX HOT_SPOT_CMD and the STA global UID.
// Wire contract: Linux v5.4 fw/api/time-event.h and mvm/time-event.c.
struct ListenerTimeEvent {
    static constexpr unsigned Capacity=16, ReceiveDurationTu=128, ReceiveBudget=Capacity, ReceiveFragments=2, NotificationCapacity=2+2*ReceiveFragments, ReceiveDelayTu=64, TransmitBudget=8, Command=0x29, DurationTu=16, GuardUs=4000;
    static constexpr unsigned BulkTxTu=2*DurationTu;
    // Keep receive opportunities while a BSD packet waits for an AWDL visit.
    static constexpr unsigned DataReceiveTu=ItlAwdl::NativeSyncProfile::awPeriod;
    static constexpr unsigned ReceiveLookaheadUs=(ReceiveDelayTu+ReceiveDurationTu)*1024+GuardUs;
    static constexpr unsigned DataReceiveLookaheadUs=(ReceiveFragments+1)*DataReceiveTu*1024+GuardUs;
    enum Phase:uint32_t { Idle, Adding, AwaitStart, Running, Removing, Ended, Refused, Uncertain, CancelledBeforeStart };
    struct Receipt {
        uint32_t queue=Invalid,slot=Invalid,replies=0,bytes=0,error=0;
        uint8_t packet[24]={};
    };
    struct Event {
        uint8_t add[36]={},remove[36]={},notifications[NotificationCapacity][24]={};
        Receipt addReceipt,removeReceipt,flushReceipt;
        uint8_t flush[8]={};
        uint32_t endWhilePending=0,flushAttempted=0,flushReason=0,unexpectedFragments=0,witnesses=0,witnessGp2=0;
        uint64_t witnessNs=0,fragmentStartNs=0,fragmentEndNs=0;
        uint32_t uidKnown=0,totalWitnesses=0,fragmentSerial=0,fragmentOpen=0,fragmentStartGp2=0,fragmentEndGp2=0,fragmentFaults=0,notificationDropped=0;
        uint32_t uid=0,startGp2=0,endGp2=0,starts=0,ends=0,failures=0,notificationCount=0,ignored=0;
        Phase phase=Idle;
        uint32_t planGp2=0,planSyncGp2=0,planStreak=0,planDelayUs=UINT32_MAX;
        uint64_t requestedNs=0,startNs=0,endNs=0;
        uint32_t requestGp2=0,requestClockKnown=0;
        uint64_t startWaitNs=0;uint32_t startWaitReason=0,startWaitStation=0,startWaitPhase=0,startWaitSleep=0;
        uint64_t notificationNs[NotificationCapacity]={};
        uint64_t admissionBeforeNs=0,admissionAfterNs=0;
        uint32_t admissionStage=0,admissionGp2=0,buildFailure=0,recovered=0;
        uint16_t notificationDepth[NotificationCapacity]={},startDepth=0,endDepth=0;
        uint32_t dataSubmissions=0,dataAckBytes=0,pendingData=0;
        bool controlSubmitted=false,uploadChecked=false,uploadPeerPresent=false,uploadCommonOpen=false,uploadEligible=false;
        enum UploadBlock : uint8_t { Schedule=1, Setup=2, Dequeue=4, Submit=8 };
        uint8_t uploadBlock=0,uploadSubmitError=0;
        uint64_t busySince=0,dataBusyNs=0,lastDataNs=0;
        void closeBusy(uint64_t now){
            if(busySince && now>=busySince){dataBusyNs+=now-busySince;lastDataNs=now;}
            busySince=0;
        }
    } events[Capacity];
    struct WindowUsage {
        uint64_t visits=0,backlogged=0,windowNs=0,busyNs=0,ackedBytes=0,endDepthSum=0,emptyVisits=0,endPending=0,idleTailNs=0;
        uint64_t controlOnly=0,bulkVisits=0,emptyUploadChecked=0,emptyUploadPeerPresent=0,emptyUploadCommonOpen=0;
        uint64_t controlUploadChecked=0,controlUploadEligible=0;
        void add(const Event &e){
            if(read(e.add+8)!=9 || e.starts!=1 || e.ends!=1 || e.failures || e.notificationDropped ||
               e.fragmentFaults || e.endNs<e.startNs)return;
            ++visits;
            if(!e.startDepth)return;
            controlOnly+=e.controlSubmitted && !e.dataSubmissions;
            if(!e.dataSubmissions && e.uploadChecked){
                ++emptyUploadChecked;
                controlUploadChecked+=e.controlSubmitted;
                controlUploadEligible+=e.controlSubmitted && e.uploadEligible;
                emptyUploadPeerPresent+=e.uploadPeerPresent;
                emptyUploadCommonOpen+=e.uploadCommonOpen;
            }
            bulkVisits+=read(e.add+28)==BulkTxTu;
            ++backlogged;windowNs+=e.endNs-e.startNs;busyNs+=e.dataBusyNs;ackedBytes+=e.dataAckBytes;
            if(e.endDepth)idleTailNs+=e.endNs-(e.lastDataNs?e.lastDataNs:e.startNs);
            endDepthSum+=e.endDepth;emptyVisits+=!e.dataSubmissions;endPending+=e.pendingData!=0;
        }
    } retiredUsage;
    WindowUsage windowUsage()const{
        auto totals=retiredUsage;
        for(unsigned i=0;i<count;++i)totals.add(events[i]);
        return totals;
    }
    void frameSubmitted(uint32_t uid,uint64_t at,bool data){
        if(!nativeData || !count)return;
        auto &e=events[count-1];
        if(e.phase!=Running || read(e.add+8)!=9 || e.uid!=uid || at<e.startNs)return;
        if(!data){e.controlSubmitted=true;return;}
        ++e.dataSubmissions;
        if(!e.pendingData++)e.busySince=at;
    }
    void dataReply(uint32_t uid,uint64_t at){
        if(!nativeData || !count)return;
        auto &e=events[count-1];
        if(e.uid==uid && !e.ends && e.pendingData && !--e.pendingData)e.closeBusy(at);
    }
    SharedMacResources::Ticket ticket;
    uint32_t count=0,physicalStops=0;
    uint32_t frameUid[Capacity]={};
    uintptr_t thread=0;
    uintptr_t flushThread=0;
    bool removing=false,nativeData=false;
    uint32_t historyDropped=0,retiredThroughGp2=0;
    uint64_t retiredThroughNs=0;
    unsigned transmitLimit()const{return nativeData?0:TransmitBudget;} // Zero: no cumulative native quota.
    static uint32_t read(const uint8_t *p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
    static void word(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
    bool same(const SharedMacResources::Ticket &t)const {
        return ticket.valid() && t.serial==ticket.serial && t.generation==ticket.generation &&
            t.dmaEpoch==ticket.dmaEpoch && t.mac==ticket.mac && t.phy==ticket.phy &&
            t.tsf==ticket.tsf && t.binding==ticket.binding && t.role==ticket.role && t.lmac==ticket.lmac &&
            t.ledgerEpoch==ticket.ledgerEpoch && t.phyRevision==ticket.phyRevision && t.separate==ticket.separate &&
            t.homePhy==ticket.homePhy && t.homePhyRevision==ticket.homePhyRevision;
    }
    bool blocked()const {
        if(thread||flushThread)return true;
        if(!count)return false;
        const auto phase=events[count-1].phase;
        return phase!=Ended && phase!=Refused && phase!=CancelledBeforeStart;
    }
    bool blocks(const SharedMacResources::Ticket &t)const{return same(t)&&blocked();}
    bool reset(const SharedMacResources::Ticket &t) {
        if(blocked() || !t.valid() || !t.generation || !t.dmaEpoch || !t.separate || (t.role!=2 && t.role!=6) ||
           (t.mac&255)>=4 || (t.phy&255)>=3 || t.phy==t.homePhy)return false;
        // Reset in place: a whole-lease temporary can consume most of a kernel stack.
        for(auto &e:events)e={};
        for(auto &uid:frameUid)uid=0;
        retiredUsage={};ticket=t;count=physicalStops=historyDropped=retiredThroughGp2=0;retiredThroughNs=0;
        thread=flushThread=0;removing=nativeData=false;return true;
    }
    // History is not a resource budget. Only the native scope may reuse it,
    // after the transport proves queue2 and its DMA owner are both idle.
    // Keep the current event and all unresolved evidence. A firmware END's GP2
    // timestamp fences late notifications even after its UID leaves the log.
    bool reuseHistory(const SharedMacResources::Ticket &t,bool txIdle) {
        if(!same(t)||!nativeData||t.role!=6||!txIdle||blocked()||physicalStops)return false;
        if(count<Capacity)return true;
        const auto &old=events[0];
        const bool cancelled=old.phase==CancelledBeforeStart;
        const auto ns=cancelled?old.notificationNs[0]:old.endNs;
        const auto gp2=cancelled?read(old.notifications[0]):old.endGp2;
        if((!cancelled && (old.phase!=Ended || old.ends!=1)) || !old.uidKnown || !ns || ns<old.requestedNs ||
           (retiredThroughNs && (ns<retiredThroughNs || uint32_t(gp2-retiredThroughGp2)>=0x80000000u)))return false;
        retiredUsage.add(old);retiredThroughGp2=gp2;retiredThroughNs=ns;
        if(historyDropped!=UINT32_MAX)++historyDropped;
        for(unsigned i=1;i<count;++i)events[i-1]=events[i];
        --count;events[count]={};return true;
    }
    bool beginAdd(const SharedMacResources::Ticket &t,uintptr_t owner,uint64_t now,bool normalRoc=false,const uint32_t *requestGp2=nullptr,bool dataReceive=false,bool bulkTx=false) {
        if(bulkTx && (!nativeData || normalRoc || t.homePhy==Invalid))return false;
        if(dataReceive && (!nativeData || !normalRoc))return false;
        if(!same(t)||blocked()||thread||!owner||!now||count>=Capacity)return false;
        if(nativeData && (t.role!=6 || !requestGp2 || (retiredThroughNs &&
           (now<retiredThroughNs || !uint32_t(*requestGp2-retiredThroughGp2) || uint32_t(*requestGp2-retiredThroughGp2)>=0x80000000u))))return false;
        if(nativeData && count){const auto &last=events[count-1];
            if(last.phase==Ended && (now<last.endNs || uint32_t(*requestGp2-last.endGp2)>=0x80000000u))return false;
        }
        unsigned receives=0;for(unsigned i=0;i<count;++i)if(read(events[i].add+8)==4)++receives;
        if(normalRoc?(t.role!=6 || (!nativeData&&receives>=ReceiveBudget)):(!nativeData&&count-receives>=TransmitBudget))return false;
        auto &e=events[count++];e={};e.phase=Adding;e.requestedNs=now;
        if(nativeData){e.requestGp2=*requestGp2;e.requestClockKnown=1;}
        word(e.add,t.mac);word(e.add+4,1);word(e.add+8,normalRoc?4:9); // NORMAL ROC or dedicated management-TX priority.
        word(e.add+16,dataReceive?DataReceiveTu:normalRoc?ReceiveDelayTu:16);word(e.add+24,1);word(e.add+28,dataReceive?DataReceiveTu:normalRoc?ReceiveDurationTu:bulkTx?BulkTxTu:DurationTu);
        e.add[32]=1;e.add[33]=normalRoc?ReceiveFragments:0; // Only a witnessed open fragment grants NORMAL ROC TX.
        e.add[34]=normalRoc?0x33:3;e.add[35]=8; // HOST START|END and START_IMMEDIATELY (bit11).
        thread=owner;removing=false;return true;
    }
    bool beginRemove(const SharedMacResources::Ticket &t,uintptr_t owner) {
        if(!same(t)||thread||!owner||!count)return false;
        auto &e=events[count-1];
        if(e.phase!=AwaitStart && e.phase!=Running)return false;
        word(e.remove,t.mac);word(e.remove+4,3);word(e.remove+8,e.uid);
        e.phase=Removing;thread=owner;removing=true;return true;
    }
    bool permits(const iwm_host_cmd *cmd,const SharedMacResources::Ticket &t,uintptr_t owner)const {
        if(!same(t)||!count||!thread||owner!=thread||!cmd||cmd->id!=Command||
           cmd->flags!=IWM_CMD_WANT_RESP||!cmd->data[0]||cmd->len[0]!=36||cmd->len[1])return false;
        const auto &e=events[count-1];
        const auto type=read(e.add+8),duration=read(e.add+28);
        const bool shortRx=nativeData && type==4 && duration==DataReceiveTu;
        if(!((type==9 && (duration==DurationTu || (nativeData && ticket.role==6 && ticket.homePhy!=Invalid && duration==BulkTxTu))) || (ticket.role==6 && type==4 && (duration==ReceiveDurationTu || shortRx))))return false;
        const auto p=static_cast<const uint8_t*>(cmd->data[0]);
        if(read(p)!=t.mac || read(p+4)!=(removing?3u:1u) || read(p+8)!=(removing?e.uid:read(e.add+8)))return false;
        if(removing){for(unsigned i=12;i<36;++i)if(p[i])return false;}
        else if(read(p+12)||read(p+16)!=(shortRx?DataReceiveTu:type==4?ReceiveDelayTu:16)||read(p+20)||read(p+24)!=1||read(p+28)!=read(e.add+28)||
                p[32]!=1||p[33]!=(type==4?ReceiveFragments:0)||p[34]!=(type==4?0x33:3)||p[35]!=8)return false;
        return !memcmp(p,removing?e.remove:e.add,36);
    }
    bool beginFlush(const SharedMacResources::Ticket &t,uintptr_t owner,uint64_t now=0,uint32_t revoked=0,unsigned queue=2) {
        if(queue!=2 && queue!=18 && queue!=19)return false;
        if(!same(t)||!count||thread||flushThread||!owner)return false;
        auto &e=events[count-1];
        const bool ended=e.phase==Ended && e.endWhilePending;
        const bool scoped=t.role==6 && (read(e.add+8)==4 || read(e.add+8)==9) && (e.admissionStage==5 || e.admissionStage==6);
        const bool eventLimit=scoped && e.startNs && now>=e.startNs && now-e.startNs>=read(e.add+28)*1024000ULL;
        const bool revokedSubmission=scoped && revoked;
        if((!ended && !eventLimit && !revokedSubmission) || e.flushAttempted)return false;
        e.flushReason=ended?1:revokedSubmission?3:4;
        word(e.flush,1u<<queue);e.flush[4]=2; // Only the ring owning the expired frame.
        e.flushAttempted=1;flushThread=owner;return true;
    }
    bool permitsFlush(const iwm_host_cmd *cmd,const SharedMacResources::Ticket &t,uintptr_t owner)const {
        return same(t)&&count&&flushThread&&owner==flushThread&&cmd&&cmd->id==0x1e&&
            cmd->flags==0&&cmd->data[0]&&cmd->len[0]==8&&!cmd->len[1]&&
            (read(events[count-1].flush)==4 || read(events[count-1].flush)==(1u<<18) || read(events[count-1].flush)==(1u<<19)) &&
            read(static_cast<const uint8_t*>(cmd->data[0])+4)==2 && !memcmp(cmd->data[0],events[count-1].flush,8);
    }
    void beginCommand(uint32_t id,uint32_t queue,uint32_t slot) {
        if(id==0x1e && flushThread && count){auto &r=events[count-1].flushReceipt;if(r.slot==Invalid){r.queue=queue;r.slot=slot;}return;}
        if(id!=Command||!thread||!count)return;
        auto &r=removing?events[count-1].removeReceipt:events[count-1].addReceipt;
        if(r.slot==Invalid){r.queue=queue;r.slot=slot;}
    }
    void reply(uint32_t id,uint32_t queue,uint32_t slot,uint32_t generation,uint64_t dma,const void *raw,size_t bytes) {
        if(id==0x1e && flushThread && count && raw && generation==ticket.generation && dma==ticket.dmaEpoch){
            auto &r=events[count-1].flushReceipt;
            if(r.slot!=Invalid && queue==r.queue && slot==r.slot){++r.replies;r.bytes=uint32_t(bytes);if(bytes<=24)memcpy(r.packet,raw,bytes);}return;
        }
        if(id!=Command||!thread||!count||generation!=ticket.generation||dma!=ticket.dmaEpoch||!raw)return;
        auto &r=removing?events[count-1].removeReceipt:events[count-1].addReceipt;
        if(queue!=r.queue||slot!=r.slot||r.slot==Invalid)return;
        ++r.replies;r.bytes=uint32_t(bytes);if(bytes==sizeof(r.packet))memcpy(r.packet,raw,bytes);
    }
    bool finishFlush(int error,uint32_t generation,uint64_t dma) {
        if(!flushThread||!count)return false;flushThread=0;auto &r=events[count-1].flushReceipt;r.error=uint32_t(error);
        bool valid=!error&&generation==ticket.generation&&dma==ticket.dmaEpoch&&r.replies==1&&r.bytes==8;
        if(valid){const auto pkt=reinterpret_cast<const iwm_rx_packet*>(r.packet);
            valid=pkt->hdr.code==0x1e&&!pkt->hdr.flags&&pkt->hdr.idx==r.slot&&pkt->hdr.qid==r.queue&&iwm_rx_packet_payload_len(pkt)==0;}
        // An unconfirmed published queue flush must not spill into a future owner.
        if(!valid && r.slot!=Invalid)events[count-1].phase=Uncertain;
        return valid;
    }
    bool retiredUid(uint32_t uid)const {
        for(unsigned i=0;i+1<count;++i)if(events[i].uid==uid && events[i].phase==Ended)return true;
        return false;
    }
    static void closeFragment(Event &e,uint32_t gp2,uint64_t now) {
        e.fragmentOpen=0;e.fragmentEndGp2=gp2;e.fragmentEndNs=now;
        e.witnesses=0;e.witnessGp2=0;e.witnessNs=0;
    }
    bool apply(const uint8_t *p,uint64_t now,uint16_t depth=0) {
        auto &e=events[count-1];const auto uid=read(p+8),action=read(p+16),status=read(p+20),gp2=read(p);
        if(read(p+12)!=ticket.mac||uid!=e.uid||!action||(action&~0x33u))return false;
        if(e.phase==Ended||e.phase==Refused||e.phase==CancelledBeforeStart){++e.ignored;return false;}
        // Even after a log overflow, a validated actual END remains retirement evidence.
        if(e.phase==Uncertain && !(action&2))return false;
        if(!status){++e.failures;closeFragment(e,gp2,now);}
        if(status && (action&1) && e.phase==AwaitStart){e.startDepth=depth;++e.starts;e.startGp2=gp2;e.startNs=now;e.phase=Running;}
        else if(status && (action&1)){++e.fragmentFaults;closeFragment(e,gp2,now);}
        if(read(e.add+8)==9 && (action&0x30)){++e.fragmentFaults;closeFragment(e,gp2,now);}
        if(read(e.add+8)==4 && (action&0x30) && status){
            if(!e.add[33]){e.unexpectedFragments=1;closeFragment(e,gp2,now);}
            else if(status && (action&0x30)==0x10 && e.phase==Running && e.starts==1 &&
                    !e.fragmentOpen && e.fragmentSerial<e.add[33] && !e.fragmentFaults && !e.notificationDropped &&
                    (!e.fragmentSerial || uint32_t(gp2-e.fragmentEndGp2)<0x80000000u)){
                closeFragment(e,gp2,now);++e.fragmentSerial;e.fragmentOpen=1;e.fragmentStartGp2=gp2;e.fragmentStartNs=now;
            }else if(action==0x22 && !e.fragmentOpen && e.fragmentSerial){}
            else if(status && (action&0x30)==0x20 && e.fragmentOpen &&
                     uint32_t(gp2-e.fragmentStartGp2)<0x80000000u && now>=e.fragmentStartNs)closeFragment(e,gp2,now);
            else{++e.fragmentFaults;closeFragment(e,gp2,now);}
        }
        if(action&2){e.endDepth=depth;e.closeBusy(now);++e.ends;e.endGp2=gp2;e.endNs=now;closeFragment(e,gp2,now);e.phase=Ended;return true;}
        return true;
    }
    bool notify(const void *raw,size_t bytes,uint32_t generation,uint64_t dma,uint64_t now,uint16_t depth=0) {
        if(!raw||bytes!=24||!count||generation!=ticket.generation||dma!=ticket.dmaEpoch)return false;
        const auto p=static_cast<const uint8_t*>(raw);auto &e=events[count-1];
        if(read(p+12)!=ticket.mac||!read(p+16)||(read(p+16)&~0x33u))return false;
        if(e.phase==Ended||e.phase==Refused||e.phase==CancelledBeforeStart){++e.ignored;return false;}
        if(retiredThroughNs && (now<retiredThroughNs || uint32_t(read(p)-retiredThroughGp2)>=0x80000000u || read(p)==retiredThroughGp2)){
            ++e.ignored;return false;
        }
        // An ADD's actual device-clock floor separates a reused UID from old IRQs.
        if(e.requestClockKnown && (now<e.requestedNs || !uint32_t(read(p)-e.requestGp2) || uint32_t(read(p)-e.requestGp2)>=0x80000000u)){
            ++e.ignored;return false;
        }
        if(!e.requestClockKnown && retiredUid(read(p+8))){++e.ignored;return false;}
        if(e.phase!=Adding && (!e.uidKnown || read(p+8)!=e.uid)){++e.ignored;return false;}
        for(unsigned i=0;i<e.notificationCount;++i)if(!memcmp(e.notifications[i],p,24)){++e.ignored;return false;}
        if(e.notificationCount>=NotificationCapacity){
            if(e.notificationDropped!=UINT32_MAX)++e.notificationDropped;
            closeFragment(e,read(p),now);e.phase=Uncertain;
            if(e.uidKnown && (read(p+16)&2)){
                e.notificationNs[NotificationCapacity-1]=now;memcpy(e.notifications[NotificationCapacity-1],p,24);
                return apply(p,now,depth);
            }
            return false;
        }
        e.notificationDepth[e.notificationCount]=depth;
        e.notificationNs[e.notificationCount]=now;memcpy(e.notifications[e.notificationCount++],p,24);
        return e.phase==Adding?true:apply(p,now,depth);
    }
    bool finish(int error,const iwm_rx_packet *packet,size_t bytes,uint32_t generation,uint64_t dma) {
        if(!thread||!count)return false;
        auto &e=events[count-1];auto &r=removing?e.removeReceipt:e.addReceipt;r.error=uint32_t(error);
        const bool remove=removing;thread=0;removing=false;
        // An ADD receipt cannot recover notifications lost before its UID was known.
        if(e.phase==Uncertain)return false;
        if(generation!=ticket.generation||dma!=ticket.dmaEpoch){e.phase=Uncertain;return false;}
        if(r.slot==Invalid && !r.replies){if(!remove)e.phase=Refused;return false;}
        if(error||!packet||bytes!=24||r.replies!=1||r.bytes!=24||memcmp(packet,r.packet,24)||
           packet->hdr.code!=Command||packet->hdr.flags||packet->hdr.qid!=r.queue||packet->hdr.idx!=r.slot||iwm_rx_packet_payload_len(packet)!=16){if(!remove||e.phase!=Ended)e.phase=Uncertain;return false;}
        const auto p=packet->data;const auto status=read(p),id=read(p+4),uid=read(p+8),mac=read(p+12);
        if(mac!=ticket.mac||(!remove && id!=read(e.add+8))||(!remove&&!e.requestClockKnown&&retiredUid(uid))|| (remove&&uid!=e.uid)){
            if(!remove||e.phase!=Ended)e.phase=Uncertain;return false;
        }
        // IWM's native caller accepts status0; the public header documents bit0.
        // Neither convention grants RF access: only the matching successful START does.
        if(status>1){
            if(!remove && !e.notificationCount)e.phase=Refused;else if(e.phase!=Ended)e.phase=Uncertain;
            return false;
        }
        if(remove)return true; // REMOVE acceptance is not event retirement; require END.
        e.uid=uid;e.uidKnown=1;e.phase=AwaitStart;
        for(unsigned i=0;i<e.notificationCount;++i){
            if(read(e.notifications[i]+8)!=e.uid){
                if(e.requestClockKnown){++e.ignored;continue;}
                e.phase=Uncertain;return false;
            }
            apply(e.notifications[i],e.notificationNs[i],e.notificationDepth[i]);
        }
        return e.phase!=Uncertain;
    }
    // Matching START/END is RF authority; receive-first is retained for the probe.
    bool mayTransmit(const SharedMacResources::Ticket &t,uint32_t gp2,bool requireReceive=true,
                     unsigned budgetUs=0)const {
        if(!same(t)||!count)return false;const auto &e=events[count-1];
        const unsigned duration=read(e.add+28);
        if(duration*1024<=GuardUs)return false;
        const bool normal=t.role==6 && read(e.add+8)==4 && e.add[33] && !e.unexpectedFragments && !e.fragmentFaults && !e.notificationDropped && e.fragmentOpen && uint32_t(gp2-e.fragmentStartGp2)<duration*1024 &&
            (!requireReceive || (e.witnesses && e.witnessNs && uint32_t(e.witnessGp2-e.fragmentStartGp2)<duration*1024 && uint32_t(gp2-e.witnessGp2)<duration*1024));
        // Whole-event upper bound only; notifications do not predict a fragment tail.
        const unsigned usable=duration*1024-GuardUs;
        return budgetUs<usable && (read(e.add+8)==9 || normal) && e.phase==Running &&
            e.starts==1 && !e.failures && uint32_t(gp2-e.startGp2)<usable-budgetUs;
    }
    // A delayed START can consume part of the requested grant. Bound the retry
    // lifetime against both clocks without charging the START guard twice.
    bool aggregateFits(const SharedMacResources::Ticket &t,uint32_t gp2,unsigned budgetUs)const{
        if(!mayTransmit(t,gp2,false,budgetUs))return false;
        const auto &e=events[count-1];
        return read(e.add+8)==9 && e.requestClockKnown &&
               uint32_t(gp2-e.requestGp2)<read(e.add+28)*1024-budgetUs;
    }
    // A single MPDU has a bounded START-relative firmware lifetime. Only the
    // aggregate queue also needs the request-relative group budget.
    bool singleTxOnly(const SharedMacResources::Ticket &t,uint32_t gp2,unsigned peerUs,
                      unsigned shortUs,unsigned fullUs)const{
        return eventSubmissionCurrent(uid(),2) && events[count-1].requestClockKnown &&
            peerUs>=shortUs && mayTransmit(t,gp2,false,shortUs) &&
            (peerUs<fullUs || !aggregateFits(t,gp2,fullUs));
    }
    // A refill can wait behind a full retry of the preceding group. Shorten
    // only the new descriptor, and check both firmware clocks and the peer.
    unsigned refillLifetime(const SharedMacResources::Ticket &t,uint32_t gp2,unsigned peerUs,
                            unsigned fullUs,unsigned shortUs)const{
        if(peerUs>=2*fullUs && aggregateFits(t,gp2,2*fullUs))return fullUs;
        const unsigned needed=fullUs+shortUs;
        return peerUs>=needed && aggregateFits(t,gp2,needed)?shortUs:0;
    }
    bool noteReceive(const SharedMacResources::Ticket &t,uint32_t gp2,uint64_t now){
        if(!same(t)||!count||t.role!=6||!now)return false;auto &e=events[count-1];
        if(read(e.add+8)!=4 || !e.add[33] || !e.fragmentOpen || e.fragmentFaults || e.notificationDropped || e.unexpectedFragments || e.phase!=Running || e.starts!=1 || e.failures ||
           now<e.fragmentStartNs || uint32_t(gp2-e.fragmentStartGp2)>=read(e.add+28)*1024 || uint32_t(gp2-e.startGp2)>=read(e.add+28)*1024-GuardUs)return false;
        if(e.witnesses!=UINT32_MAX)++e.witnesses;if(e.totalWitnesses!=UINT32_MAX)++e.totalWitnesses;e.witnessGp2=gp2;e.witnessNs=now;return true;
    }
    // Host receipt bound is conservative evidence, never an on-air timestamp.
    bool completionInWindow(uint64_t completed,bool requireReceive=true)const {
        if(!count)return false;const auto &e=events[count-1];
        const bool normal=ticket.role==6 && read(e.add+8)==4 && e.add[33] && !e.unexpectedFragments && !e.fragmentFaults && !e.notificationDropped && e.fragmentOpen && completed>=e.fragmentStartNs && (!requireReceive || (e.witnesses && e.witnessNs && completed>=e.witnessNs));
        return (read(e.add+8)==9 || normal) && e.starts==1 && !e.failures && completed>=e.startNs &&
            completed-e.startNs<read(e.add+28)*1024ULL*1000;
    }
    bool submissionCurrent(uint32_t uid,uint32_t fragment,bool requireReceive=true)const {
        if(!count || !fragment)return false;const auto &e=events[count-1];
        return e.uid==uid && e.fragmentSerial==fragment && e.fragmentOpen && e.phase==Running &&
            e.starts==1 && !e.failures && !e.fragmentFaults && !e.notificationDropped && (!requireReceive || (e.witnesses && e.witnessNs));
    }
    // Scope1 is untimed NORMAL warmup; scope2 is a nonfragmented management event.
    bool eventSubmissionCurrent(uint32_t uid,uint32_t scope=1)const {
        if(!count || ticket.role!=6 || (scope!=1 && scope!=2))return false;const auto &e=events[count-1];
        return read(e.add+8)==(scope==1?4u:9u) && (scope!=2 || !e.add[33]) && e.uidKnown && e.uid==uid && e.phase==Running && e.starts==1 &&
            !e.ends && !e.failures && !e.fragmentFaults && !e.unexpectedFragments && !e.notificationDropped;
    }
    bool inDedicatedTxGrant(uint32_t gp2)const{
        if(!eventSubmissionCurrent(uid(),2))return false;
        const auto &event=events[count-1];
        return uint32_t(gp2-event.startGp2)<read(event.add+28)*1024u;
    }
    bool runningControlTx()const{
        return count && events[count-1].controlSubmitted && eventSubmissionCurrent(uid(),2);
    }
    bool eventCompletionInWindow(uint32_t uid,uint64_t completed,uint32_t scope=1)const {
        if(!eventSubmissionCurrent(uid,scope))return false;const auto &e=events[count-1];
        return completed>=e.startNs && completed-e.startNs<read(e.add+28)*1024000ULL;
    }
    // Scheduling hint from a completed dedicated visit on this lease. Actual
    // START, current GP2 and peer admission are still required before TX.
    uint32_t lastTxStartDelayUs()const{
        for(unsigned i=count;i>0;--i){
            const auto &e=events[i-1];
            if(read(e.add+8)!=9 || e.phase!=Ended || !e.uidKnown || !e.requestClockKnown ||
               e.starts!=1 || e.ends!=1 || e.failures || e.notificationDropped ||
               e.fragmentFaults || e.unexpectedFragments || e.endWhilePending)continue;
            const uint32_t elapsed=e.startGp2-e.requestGp2;
            if(elapsed<=read(e.add+16)*1024u)return elapsed;
        }
        return 0;
    }
    bool retiredScanTx(uint64_t requestedAfter)const {
        if (!count || blocked() || physicalStops || ticket.role!=6) return false;
        const auto &v=events[count-1];
        return v.requestedNs>=requestedAfter && v.startWaitStation==64 && v.startWaitReason==3 &&
            v.uidKnown && v.phase==Ended && v.starts==1 && v.ends==1 && !v.failures &&
            !v.fragmentFaults && !v.unexpectedFragments && !v.notificationDropped &&
            !v.endWhilePending && !v.admissionStage && !v.flushAttempted && read(v.add+8)==9 && !v.add[33];
    }
    bool retireCancelledBulkStart(uint32_t gp2,uint64_t now){
        if(!nativeData || ticket.role!=6 || physicalStops || thread || flushThread || !count)return false;
        auto &e=events[count-1];
        if(e.phase!=Removing || !e.uidKnown || !e.requestClockKnown || read(e.add+8)!=9 ||
           read(e.add+28)!=BulkTxTu || e.add[33] || e.startWaitReason!=5 || e.starts || e.ends ||
           e.notificationCount!=1 || e.failures!=1 || e.notificationDropped || e.fragmentFaults ||
           e.dataSubmissions || e.controlSubmitted || e.pendingData || e.flushAttempted || e.admissionStage)return false;
        const auto wire=e.notifications[0];
        // API46 START status zero explicitly means "not executed". Require the matching
        // REMOVE and both clocks past the entire finite grant before reusing its lane.
        const auto span=(read(e.add+16)+BulkTxTu)*1024;
        const auto age=uint32_t(gp2-read(wire));
        if(read(wire+8)!=e.uid || read(wire+12)!=ticket.mac || read(wire+16)!=1 || read(wire+20) ||
           age<span || age>=0x80000000u || now<e.notificationNs[0] || now-e.notificationNs[0]<uint64_t(span)*1000 ||
           e.removeReceipt.error || e.removeReceipt.slot==Invalid || e.removeReceipt.replies!=1 ||
           e.removeReceipt.bytes!=24 || read(e.removeReceipt.packet+16)!=e.uid)return false;
        e.phase=CancelledBeforeStart;return true;
    }
    bool retiredStartRefusal()const {
        if(blocked() || !count || ticket.role!=6 || physicalStops)return false;const auto &e=events[count-1];
        if(e.phase==CancelledBeforeStart)return true;
        if(read(e.add+8)!=9 || e.add[33] || !e.uidKnown || e.phase!=Ended || e.starts || e.startNs || e.ends!=1 ||
           (e.startWaitReason!=5 && !(e.startWaitReason==8 && e.startWaitPhase==Ended && e.startWaitNs>=e.endNs &&
            !e.endWhilePending && !e.admissionStage && !e.flushAttempted)) || e.fragmentFaults || e.unexpectedFragments || e.notificationDropped || e.notificationCount!=2 ||
           e.addReceipt.error || e.addReceipt.slot==Invalid || e.addReceipt.replies!=1 || e.addReceipt.bytes!=24 ||
           e.removeReceipt.slot!=Invalid || e.removeReceipt.replies)return false;
        for(unsigned i=0;i<2;++i)if(read(e.notifications[i]+8)!=e.uid || read(e.notifications[i]+12)!=ticket.mac)return false;
        const auto endStatus=read(e.notifications[1]+20);
        return read(e.notifications[0]+16)==1 && !read(e.notifications[0]+20) &&
            read(e.notifications[1]+16)==2 && endStatus<=1 && e.failures==(endStatus?1u:2u) &&
            e.notificationNs[0]>=e.requestedNs && e.notificationNs[1]>=e.notificationNs[0] && e.endNs==e.notificationNs[1];
    }
    bool retiredLateTx(uint64_t requestedAfter)const {
        if(!nativeData || ticket.role!=6 || !count || blocked() || physicalStops)return false;
        const auto &e=events[count-1];
        if(e.requestedNs<requestedAfter || read(e.add+8)!=9 || e.add[33] || !e.uidKnown ||
           !e.requestClockKnown || e.phase!=Ended || e.startWaitReason!=8 || e.startWaitPhase!=Ended ||
           e.startWaitStation || e.startWaitNs<e.endNs || e.starts!=1 || e.ends!=1 || e.failures ||
           e.notificationCount!=2 || e.fragmentFaults || e.unexpectedFragments || e.notificationDropped ||
           e.endWhilePending || e.admissionStage || e.flushAttempted || e.recovered ||
           e.addReceipt.error || e.addReceipt.slot==Invalid || e.addReceipt.replies!=1 || e.addReceipt.bytes!=24 ||
           e.removeReceipt.slot!=Invalid || e.removeReceipt.replies)return false;
        for(unsigned i=0;i<2;++i){
            const auto wire=e.notifications[i];
            if(read(wire+8)!=e.uid || read(wire+12)!=ticket.mac ||
               read(wire+16)!=i+1 || read(wire+20)!=1)return false;
        }
        return e.startNs>=e.requestedNs && e.endNs>=e.startNs && e.startNs==e.notificationNs[0] &&
            e.endNs==e.notificationNs[1] && e.startGp2==read(e.notifications[0]) &&
            e.endGp2==read(e.notifications[1]) && uint32_t(e.endGp2-e.startGp2)<0x80000000u;
    }
    // For a detached NORMAL ROC interrupted by a station scan, END retires
    // the allocation even if the firmware denied a start or truncated a fragment.
    // No fragment in this history can be used to admit new traffic.
    bool retiredDetachedReceive()const {
        if(!nativeData || ticket.role!=6 || !ticket.separate || ticket.homePhy!=Invalid ||
           !count || blocked() || physicalStops)return false;
        const auto &e=events[count-1];
        if(e.startWaitReason!=3 || e.startWaitStation!=64 || read(e.add+8)!=4 ||
           !e.add[33] || !e.uidKnown || !e.requestClockKnown || e.phase!=Ended ||
           e.ends!=1 || e.starts>1 || e.fragmentOpen || e.unexpectedFragments || e.notificationDropped ||
           e.endWhilePending || e.flushAttempted || e.admissionStage || e.removeReceipt.slot!=Invalid ||
           e.removeReceipt.replies || e.addReceipt.error || e.addReceipt.slot==Invalid ||
           e.addReceipt.replies!=1 || e.addReceipt.bytes!=24 || !e.notificationCount)return false;
        uint32_t clock=e.requestGp2;
        uint64_t ns=e.requestedNs;
        for(unsigned i=0;i<e.notificationCount;++i){
            const auto wire=e.notifications[i];
            const auto action=read(wire+16);
            if(read(wire+8)!=e.uid || read(wire+12)!=ticket.mac || !action || (action&~0x33u) ||
               read(wire+20)>1 || bool(action&1)!=(i==0) ||
               bool(action&2)!=(i+1==e.notificationCount) ||
               uint32_t(read(wire)-clock)>=0x80000000u || e.notificationNs[i]<ns)return false;
            clock=read(wire);ns=e.notificationNs[i];
        }
        return clock==e.endGp2 && ns==e.endNs;
    }
    bool retiredScanReceive()const {
        if(!nativeData || ticket.role!=6 || !count || blocked() || physicalStops)return false;
        const auto &e=events[count-1];
        // Firmware can also report successful fragment and whole-event END together.
        const bool combined=e.notificationCount==2;
        const unsigned expectedFailures=combined?0u:1u;
        if(read(e.add+8)!=4 || !e.uidKnown || !e.requestClockKnown || e.phase!=Ended ||
           e.starts!=1 || e.ends!=1 || e.failures!=expectedFailures || e.fragmentSerial!=1 || e.fragmentOpen ||
           (!combined && e.notificationCount!=3) || e.fragmentFaults || e.unexpectedFragments || e.notificationDropped ||
           e.endWhilePending || e.admissionStage || e.flushAttempted || e.removeReceipt.slot!=Invalid ||
           e.addReceipt.error || e.addReceipt.slot==Invalid || e.addReceipt.replies!=1 || e.addReceipt.bytes!=24)return false;
        const uint32_t actions[]={0x11,combined?0x22u:0x20u,2};
        uint64_t lastNs=e.requestedNs;uint32_t clock=e.requestGp2;
        for(unsigned i=0;i<e.notificationCount;++i){
            const auto wire=e.notifications[i];
            if(read(wire+8)!=e.uid || read(wire+12)!=ticket.mac || read(wire+16)!=actions[i] ||
               read(wire+20)!=(i==0 || i==1?1u:0u) || uint32_t(read(wire)-clock)>=0x80000000u || e.notificationNs[i]<lastNs)return false;
            lastNs=e.notificationNs[i];clock=read(wire);
        }
        return e.startNs==e.notificationNs[0] && e.endNs==lastNs && e.endGp2==clock;
    }
    // A failed END after a successful, unfragmented TX START can close a
    // visit. Reuse still requires the matching TX reclaim and flush reply.
    bool failedTxEndOnly()const {
        if(!count)return false;
        const auto &e=events[count-1];
        if(!e.requestClockKnown || e.notificationCount!=2 || e.failures!=1 ||
           read(e.add+8)!=9 || e.add[33] || e.notificationDropped)return false;
        const auto start=e.notifications[0],end=e.notifications[1];
        return read(start+8)==e.uid && read(end+8)==e.uid &&
            read(start+12)==ticket.mac && read(end+12)==ticket.mac &&
            read(start+16)==1 && read(start+20)==1 && read(end+16)==2 && read(end+20)==0 &&
            read(start)==e.startGp2 && read(end)==e.endGp2 &&
            uint32_t(e.startGp2-e.requestGp2)<0x80000000u && uint32_t(e.endGp2-e.startGp2)<0x80000000u &&
            e.requestedNs<=e.startNs && e.notificationNs[0]==e.startNs && e.notificationNs[1]==e.endNs;
    }
    bool retiredShortReceiveRefusal()const {
        if(!nativeData || ticket.role!=6 || !count || blocked() || physicalStops)return false;
        const auto &e=events[count-1];
        const bool whole=e.notificationCount==2 && !e.fragmentFaults && e.failures==2;
        if(read(e.add+8)!=4 || read(e.add+28)!=DataReceiveTu || !e.requestClockKnown ||
           !e.uidKnown || e.phase!=Ended || e.starts || e.startNs || e.ends!=1 ||
           e.notificationDropped || e.unexpectedFragments || e.fragmentOpen || e.fragmentSerial ||
           e.endWhilePending || e.flushAttempted || e.admissionStage || e.removeReceipt.slot!=Invalid ||
           e.addReceipt.error || e.addReceipt.slot==Invalid || e.addReceipt.replies!=1 || e.addReceipt.bytes!=24)return false;
        if(e.notificationCount==5)return retiredTwoFragmentRefusal(DataReceiveTu);
        const bool fragmented=e.notificationCount==3 && e.fragmentFaults==2 && e.failures==1;
        // API46 can report the refused fragment separately before the whole END.
        const bool split=e.notificationCount==4 && e.fragmentFaults==2 && e.failures==2;
        if(!whole && !fragmented && !split)return false;
        // A failed whole END can include the fragment-END bit even if no fragment opened.
        const uint32_t wholeEnd=read(e.notifications[1]+16);
        if(whole && wholeEnd!=2 && wholeEnd!=0x22)return false;
        const uint32_t actions[]={1,whole?wholeEnd:0x10u,split?0x20u:0x22u,2};
        uint32_t lastClock=e.requestGp2;uint64_t lastNs=e.requestedNs;
        for(unsigned i=0;i<e.notificationCount;++i){
            const auto wire=e.notifications[i];const auto clock=read(wire);
            if(read(wire+8)!=e.uid || read(wire+12)!=ticket.mac || read(wire+16)!=actions[i] ||
               read(wire+20)!=((!whole && (i==1 || i==2))?1u:0u) || uint32_t(clock-lastClock)>=0x80000000u ||
               e.notificationNs[i]<lastNs)return false;
            lastClock=clock;lastNs=e.notificationNs[i];
        }
        return e.endGp2==lastClock && e.endNs==lastNs;
    }
    bool retiredTwoFragmentRefusal(uint32_t duration)const {
        if(!nativeData || ticket.role!=6 || !count || blocked() || physicalStops)return false;
        const auto &e=events[count-1];
        if((duration!=DataReceiveTu && duration!=ReceiveDurationTu) || read(e.add+8)!=4 ||
           read(e.add+28)!=duration || e.add[33]!=2 || !e.requestClockKnown ||
           !e.uidKnown || e.phase!=Ended || e.starts || e.startNs || e.ends!=1 || e.failures!=1 ||
           e.notificationCount!=5 || e.fragmentFaults!=4 || e.unexpectedFragments || e.notificationDropped ||
           e.fragmentSerial || e.fragmentOpen || e.endWhilePending || e.admissionStage || e.flushAttempted ||
           e.removeReceipt.slot!=Invalid || e.addReceipt.error || e.addReceipt.slot==Invalid ||
           e.addReceipt.replies!=1 || e.addReceipt.bytes!=24)return false;
        const uint32_t actions[]={1,0x10,0x20,0x10,0x22};
        uint32_t clock=e.requestGp2;uint64_t ns=e.requestedNs;
        for(unsigned i=0;i<5;++i){
            const auto w=e.notifications[i];const auto gp2=read(w);
            if(read(w+8)!=e.uid || read(w+12)!=ticket.mac || read(w+16)!=actions[i] ||
               read(w+20)!=(i?1u:0u) || uint32_t(gp2-clock)>=0x80000000u || e.notificationNs[i]<ns)return false;
            clock=gp2;ns=e.notificationNs[i];
        }
        return e.endGp2==clock && e.endNs==ns;
    }
    uint32_t uid()const{return count?events[count-1].uid:0;}
    void hardwareStopped(uint64_t newDma) {
        if(blocked() && newDma>ticket.dmaEpoch){events[count-1].phase=Ended;thread=flushThread=0;++physicalStops;}
    }
};
}
