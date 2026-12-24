// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "CoexistenceObservation.hpp"
#include "ListenerContextTrial.hpp"
#include "SharedManagementTx.hpp"
#include "ListenerMccQuery.hpp"
#include "ListenerPowerLease.hpp"
#include "ListenerTxProfile.hpp"
#include "SharedControlSession.hpp"
#include "ListenerTimeEvent.hpp"
#include "PeerRxBa.hpp"
namespace ItlP2p {
constexpr unsigned ListenerCommandCapacity=16; // Recent completed commands plus the current MAC record.
struct ListenerCommandRecord {
    uint32_t responseCount=0;
    uint32_t command=0,length=0,flags=0,nativeError=0,proof=0;
    uint32_t queue=Invalid,slot=Invalid,responseLength=0,responseCopied=0;
    uint64_t startedNs=0,finishedNs=0,dmaBefore=0,dmaAfter=0;
    uint32_t generationBefore=0,generationAfter=0;
    uint32_t staBefore[6]={},staAfter[6]={};
    uint8_t payload[sizeof(iwm_mac_ctx_cmd)]={},response[64]={};
    CoexistenceSnapshot::Row before,after;
};
struct ListenerContextTrace {
    struct PeerLane {
        enum Phase { Empty, Configuring, QueueEnabled, Ready, StationOnly, Uncertain };
        Phase phase=Empty;
        uint8_t address[6]={};
        uint32_t txBaFourConfirmed=0,txBaRefillFrames=0,txBaDeepConfirmed=0,txBaOverEightConfirmed=0,txBaTailResubmitted=0,txBaTailBatches=0;
        uint32_t tailMs=0,tailFirstSequence=0,tailSubmitted=0,tailMissing=0;
        uint32_t txBaLiveRefills=0,txBaBeyond16=0,txBaBeyond32=0;
        uint32_t txBaRefillVisits=0,txBaRefillWindowRefusals=0;
        uint64_t serial=0,disabledSerial=0;
        bool wideTxStation=false;
        uint32_t baRequests=0,baBeforeBinding=0,rxMatched=0,rxOther=0,rxNoStation=0;
        uint8_t lastBaPeer[6]={};
        uint16_t lastBaWindow=0,lastBaSsn=0;
        uint8_t lastBaTid=0,lastBaToken=0;
        struct BaFilter {
            iwm_mac_ctx_cmd discovery={};
            bool saved=false,narrow=false,changing=false,target=false;
            uint32_t changes=0;
            iwm_mac_ctx_cmd image(bool forBa)const {
                auto c=discovery;c.action=htole32(2);
                if(forBa)c.filter_flags=htole32(IWM_MAC_FILTER_ACCEPT_GRP);
                return c;
            }
            bool permits(const iwm_host_cmd *cmd)const {
                if(!saved || !changing || cmd->id!=IWM_MAC_CONTEXT_CMD || cmd->flags ||
                   cmd->len[1] || cmd->len[0]!=sizeof(discovery) || !cmd->data[0])return false;
                const auto wanted=image(target);
                return !memcmp(&wanted,cmd->data[0],sizeof(wanted));
            }
        } filter;
        struct EarlyPeer {
            uint8_t address[6]={},mask=0;
            uint32_t seenMs[8]={};
            ItlAwdl::RxBaRequest requests[8]={};
        } early[ItlAwdl::kMaxPeers];
        uint64_t earlySerial=0;
        static constexpr uint32_t RequestAgeMs=ItlAwdl::kPeerTimeoutUs/1000;
        void pruneEarly(uint64_t owner,uint32_t now){
            for(auto &p:early){
                if(earlySerial!=owner){p.mask=0;continue;}
                for(unsigned i=0;p.mask && i<8;++i)
                    if(uint32_t(now-p.seenMs[i])>RequestAgeMs)p.mask&=~(1u<<i);
            }
            earlySerial=owner;
        }
        EarlyPeer *earlyFor(const uint8_t *peer,bool create){
            EarlyPeer *empty=nullptr;
            for(auto &p:early){
                if(p.mask && !memcmp(p.address,peer,6))return &p;
                if(!p.mask && !empty)empty=&p;
            }
            if(!create || !empty)return nullptr;
            memcpy(empty->address,peer,6);return empty;
        }
        bool recentEarlyRequest(const uint8_t *peer,uint32_t now){
            auto p=earlyFor(peer,false);if(!p)return false;
            for(unsigned tid=0;tid<8;++tid)
                if((p->mask&(1u<<tid)) && uint32_t(now-p->seenMs[tid])<=RequestAgeMs)return true;
            return false;
        }
        uint32_t pendingAtMs[8]={},baAdopted=0,baLastFwStatus=0,baLastTxError=0;
        void adoptEarly(uint32_t now){
            pruneEarly(serial,now);
            auto p=earlyFor(address,false);if(!p)return;
            for(unsigned i=0;i<8;++i)if(p->mask&(1u<<i)){
                requests[i]=p->requests[i];pendingAtMs[i]=p->seenMs[i];++baAdopted;
                recordBaEvent(AdoptRequest,i,now-p->seenMs[i],nullptr,now);
            }
            p->mask=0;
        }
        ItlAwdl::RxBaRequest requests[8]={};
        ItlAwdl::PeerRxBaWindow *rxBa[8]={};
        uint32_t baInstalled=0,baAnswers=0,baAcked=0,baRemoved=0,baErrors=0,baMpdu=0,baForeign=0;
        ItlAwdl::PeerTxBa txBa;
        uint32_t txBaQosSubmitted=0,txBaQosSingles=0,txBaPairsSubmitted=0;
        uint32_t txBaTcpConfirmed=0,txBaQuicConfirmed=0,txBaLastRate=0;
        uint8_t txBaLastProof[28]={};
        uint32_t txBaRequests=0,txBaAgreements=0,txBaMultis=0,txBaBatches=0,txBaFrames=0,txBaAcked=0,txBaErrors=0;
        uint64_t txAggregateMembers=0,txAggregateMediaUs=0,txWideMembers=0,txWideMediaUs=0;
        uint32_t txZeroMediaReports=0,txZeroRateReports=0,txWideMcsReports[10]={};
        uint32_t idleDelbaAcked=0,idleDelbaForced=0,lastRetireReasons=0,earlyRxSetups=0;
        uint64_t missingBaSeenNs[8]={},missingBaAttemptNs=0;
        uint32_t missingBaObserved=0,setupRequiredSent=0,setupRequiredAcked=0;
        struct BaEvent {
            uint32_t ms;
            uint16_t detail;
            uint8_t kind,tid,owner[6],other[6];
        } baEvents[16]={};
        enum BaEventKind { YieldRequest=1,YieldWindow,Retire,TxDelba,TxRenewed,TxTimeout,KeepHandshake,TxRenewedBatch,TxTidDisabled,AlternateBssid,TxRefused,EarlyRequest,AdoptRequest,RxConfirmed,YieldToReceiver,QuicOpenFilter,RxRequestExpired,TcpOpenFilter,TxGapClose,TxGapUnconfirmed };
        uint32_t baEventCount=0;
        void recordBaEvent(BaEventKind kind,unsigned tid,unsigned detail,const uint8_t *other,uint32_t ms){
            if(kind==KeepHandshake && baEventCount){
                const auto &last=baEvents[(baEventCount-1)%16];
                if(last.kind==kind && detail==last.detail && !memcmp(last.owner,address,6) &&
                   !memcmp(last.other,other,6))return;
            }
            auto &e=baEvents[baEventCount++%16];
            e.ms=ms;e.detail=uint16_t(detail);e.kind=kind;e.tid=uint8_t(tid);
            memcpy(e.owner,address,6);
            if(other)memcpy(e.other,other,6);else memset(e.other,0,6);
        }
        uint32_t peerDelba=0,replacedBa=0,expiredBa=0,yieldedBa=0;
        uint8_t setupRequiredTid=8,lastMissingTid=8;
        uint32_t lastMissingGp2=0;
        uint16_t lastMissingSeq=0;
        bool lastMissingRetry=false;
        uint64_t lastMissingNs=0;
        void noteUnboundAggregate(unsigned tid,unsigned sequence,uint32_t gp2,uint64_t now,bool retry,bool explicitBa){
            // VHT also uses aggregate framing for a single MPDU with an ordinary ACK.
            // For implicit BA require two distinct MPDUs in the same on-air reception.
            const bool multiple=gp2 && gp2==lastMissingGp2 && tid==lastMissingTid &&
                sequence!=lastMissingSeq && now>=lastMissingNs && now-lastMissingNs<1000000000ULL;
            // A retransmitted MPDU may lead a mixed aggregate. Either member
            // may carry Retry, but two distinct sequences must share GP2/TID.
            if(explicitBa || (multiple && (retry || lastMissingRetry)))noteMissingBa(tid,now);
            lastMissingRetry=retry;
            lastMissingTid=uint8_t(tid);lastMissingSeq=uint16_t(sequence);lastMissingGp2=gp2;lastMissingNs=now;
        }
        void noteMissingBa(unsigned tid,uint64_t now){
            if(tid<8 && !rxBa[tid] && !requests[tid].pending && !requests[tid].remove){
                missingBaSeenNs[tid]=now;++missingBaObserved;
            }
        }
        bool needsSetupNotice(unsigned tid,uint64_t now)const{
            const auto seen=missingBaSeenNs[tid];
            const uint64_t lifetime=uint64_t(RequestAgeMs)*1000000;
            return seen>missingBaAttemptNs && now>=seen && now-seen<lifetime &&
                (!missingBaAttemptNs || now-missingBaAttemptNs>=lifetime) &&
                !rxBa[tid] && !requests[tid].pending && !requests[tid].remove;
        }
        bool rxAnswerPending(unsigned tid,uint32_t model)const{
            const auto &req=requests[tid];
            const auto *window=rxBa[tid];
            return req.pending && !req.remove && window && window->installed &&
                window->modelEpoch==model && window->request.same(req);
        }
        bool rxWork()const{
            for(unsigned tid=0;tid<8;++tid)if(rxBa[tid] || requests[tid].pending)return true;
            return false;
        }
        bool rxMoveBusy()const{
            for(unsigned tid=0;tid<8;++tid)
                if(requests[tid].pending || (rxBa[tid] && rxBa[tid]->present))return true;
            return false;
        }
        bool controlCurrent(const uint8_t *f,size_t n,uint64_t owner)const {
            if(ItlAwdl::txBaClose(f,n))return matches(owner,f+4) && txBa.closingGap &&
                txBa.phase==ItlAwdl::PeerTxBa::Ready && txBa.queueEnabled;
            if(ItlAwdl::rxBaDelba(f,n) && matches(owner,f+4)){
                const unsigned tid=f[27]>>4;
                if(f[28]==ItlAwdl::SetupRequired)
                    return setupRequiredTid==tid && missingBaSeenNs[tid] && !rxBa[tid] &&
                        !requests[tid].pending && !requests[tid].remove;
                return rxBa[tid] && rxBa[tid]->installed && rxBa[tid]->closeStartedNs &&
                    !requests[tid].pending && !requests[tid].remove;
            }
            return answerCurrent(f,n,owner) || (txBa.owns(f,n) && matches(owner,f+4));
        }
        bool answerCurrent(const uint8_t *f,size_t n,uint64_t owner)const {
            if(!ItlAwdl::rxBaAnswer(f,n) || !matches(owner,f+4))return false;
            unsigned tid=(ItlAwdl::dataLe16(f+29)>>2)&15;
            return filter.narrow && !filter.changing && !requests[tid].remove && requests[tid].pending && rxBa[tid] &&
                rxBa[tid]->request.same(requests[tid]) && rxBa[tid]->ownsAnswer(f,n);
        }
        void clearBa(){
            lastMissingRetry=false;lastMissingTid=setupRequiredTid=8;missingBaAttemptNs=0;memset(missingBaSeenNs,0,sizeof(missingBaSeenNs));
            const auto token=txBa.token;
            const auto next=uint16_t((txBa.next+256)&0xf00);
            txBa={};txBa.token=token;txBa.next=next;
            for(unsigned i=0;i<8;++i){delete rxBa[i];rxBa[i]=nullptr;requests[i]={};}
        }
        // An alternate BSSID may finish an existing dialog. It cannot create one.
        bool matchesBoundBaAction(const uint8_t *f,unsigned length,const uint8_t *local,uint64_t owner)const{
            if(length<28 || f[0]!=0xd0 || (f[1]&~0x08) || f[24]!=3 ||
               memcmp(f+4,local,6) || !matches(owner,f+10))return false;
            if(txBa.matchesAnswer(f,length))return true;
            if(f[25]!=2 || length<30)return false;
            const unsigned params=ItlAwdl::dataLe16(f+26),tid=params>>12;
            if(params&0x7ff || tid>=8)return false;
            if(params&0x800)return rxBa[tid] || requests[tid].pending;
            return !tid && (txBa.phase==txBa.Ready || txBa.phase==txBa.Agreed || txBa.phase==txBa.Configuring);
        }
        void observeBa(const uint8_t *frame,unsigned length,const uint8_t *local,uint64_t owner,bool freshPeer=false,uint32_t nowMs=0){
            if(!frame || !local || length<28 || frame[0]!=0xd0 || (frame[1]&~0x08) || memcmp(frame+4,local,6) ||
               (!matches(owner,frame+10) && !freshPeer) || frame[24]!=3)return;
            const bool bound=matches(owner,frame+10);
            if(bound){
                const auto before=txBa.phase;
                txBa.observe(frame,length,nowMs);
                if(before==txBa.Waiting && txBa.phase==txBa.Refused)
                    recordBaEvent(TxRefused,0,ItlAwdl::dataLe16(frame+27),frame+10,nowMs);
                if(before==ItlAwdl::PeerTxBa::Ready && txBa.phase==ItlAwdl::PeerTxBa::NeedDisable)
                    recordBaEvent(TxDelba,0,ItlAwdl::dataLe16(frame+28),frame+10,nowMs);
            }
            if(frame[25]==2 && length>=30){
                const unsigned params=ItlAwdl::dataLe16(frame+26),tid=params>>12;
                if((params&0x800) && tid<8){
                    if(bound){
                        ++peerDelba;missingBaSeenNs[tid]=0;if(setupRequiredTid==tid)setupRequiredTid=8;
                        requests[tid].pending=false;requests[tid].remove=true;
                    }
                    else if(earlySerial==owner){auto p=earlyFor(frame+10,false);if(p)p->mask&=~(1u<<tid);}
                }
                return;
            }
            if(frame[25]!=0 || length<33)return;
            const uint16_t params=uint16_t(frame[27])|(uint16_t(frame[28])<<8);
            const unsigned tid=(params>>2)&15;
            if(!(params&2) || tid>=8 || (frame[31]&15))return;
            ItlAwdl::RxBaRequest req;
            req.pending=true;req.token=frame[26];req.ssn=(uint16_t(frame[31])|(uint16_t(frame[32])<<8))>>4;
            const unsigned asked=params>>6;
            req.window=(!asked || asked>64)?64:asked;
            if(bound){
                missingBaSeenNs[tid]=0;if(setupRequiredTid==tid)setupRequiredTid=8;
                ++baRequests;req.remove=requests[tid].remove;requests[tid]=req;pendingAtMs[tid]=nowMs;
            }else{
                pruneEarly(owner,nowMs);
                if(auto p=earlyFor(frame+10,true)){
                    p->requests[tid]=req;p->seenMs[tid]=nowMs;p->mask|=1u<<tid;
                    recordBaEvent(EarlyRequest,tid,req.token,frame+10,nowMs);
                }
                if(phase==Ready)++baForeign;else ++baBeforeBinding;
            }
            memcpy(lastBaPeer,frame+10,6);lastBaTid=uint8_t(tid);lastBaToken=req.token;
            lastBaWindow=asked;lastBaSsn=req.ssn;
        }
        uint32_t setups=0, removals=0, submissions=0, completions=0;
        bool matches(uint64_t owner,const uint8_t *destination)const {
            return phase==Ready && serial==owner && destination && !memcmp(address,destination,6);
        }
    } peerLane;
    ListenerTrialState state;
    SharedManagementTx management;
    uint8_t dataWire[80]={};bool dataAttempted=false,dataPassed=false;
    ListenerMccQuery permission;
    ListenerPowerLease power;
    SharedControlSession control;
    ListenerTimeEvent residency;
    uint32_t count=0,active=Invalid,staBefore=0,staAfter=0,channel=0;
    uint32_t phyBytes=0,ultraHb=0,queueBefore[6]={},queueAfter[6]={};
    uint32_t action=0,admissionReasons=0,staFieldsBefore[6]={},staFieldsAfter[6]={};
    bool separateQualified=false;uint32_t qualifiedGeneration=0;uint64_t qualifiedDma=0;
    ListenerCommandRecord commands[ListenerCommandCapacity];
    unsigned lastMacRecord(const SharedMacResources::Ticket &ticket)const {
        const unsigned rows=count<ListenerCommandCapacity?count:ListenerCommandCapacity;
        for(unsigned i=rows;i>0;--i){
            const auto &record=commands[i-1];
            if(record.command!=IWM_MAC_CONTEXT_CMD || record.length!=sizeof(iwm_mac_ctx_cmd) ||
               record.generationBefore!=ticket.generation || record.dmaBefore!=ticket.dmaEpoch)continue;
            const auto *cmd=reinterpret_cast<const iwm_mac_ctx_cmd*>(record.payload);
            if(le32toh(cmd->id_and_color)==ticket.mac)return i-1;
        }
        return Invalid;
    }
    const iwm_mac_ctx_cmd *currentMacImage(const SharedMacResources::Ticket &ticket)const {
        const auto index=lastMacRecord(ticket);
        if(index==Invalid || index==active)return nullptr;
        const auto &record=commands[index];
        const auto *cmd=reinterpret_cast<const iwm_mac_ctx_cmd*>(record.payload);
        // A matching older ADD cannot authorize TX after a newer MODIFY or REMOVE.
        const auto action=le32toh(cmd->action);
        if(record.nativeError || !record.finishedNs ||
           record.generationAfter!=ticket.generation || record.dmaAfter!=ticket.dmaEpoch ||
           !authoritativeMacCompletion(Completion(record.proof)) ||
           (action!=1 && action!=2) || le32toh(cmd->mac_type)!=ticket.role ||
           le32toh(cmd->tsf_id)!=ticket.tsf)return nullptr;
        return cmd;
    }
    unsigned appendCommand() {
        if(active!=Invalid || count>ListenerCommandCapacity)return Invalid;
        if(count==ListenerCommandCapacity){
            // Keep the MAC witness even when the newest command was rejected.
            const unsigned first=lastMacRecord(state.ticket)==0?1:0;
            memmove(commands+first,commands+first+1,
                    (ListenerCommandCapacity-first-1)*sizeof(commands[0]));
            --count;
        }
        active=count++;
        commands[active]={};
        return active;
    }
    void reply(uint32_t command,uint32_t queue,uint32_t slot,uint32_t generation,uint64_t dma,const void *p,size_t bytes) {
        residency.reply(command,queue,slot,generation,dma,p,bytes);
        if(active>=count || !p)return;
        auto &r=commands[active];
        if(r.command!=command || r.queue!=queue || r.slot!=slot || r.generationBefore!=generation || r.dmaBefore!=dma)return;
        if(r.responseCount!=UINT32_MAX)++r.responseCount;
        r.responseLength=uint32_t(bytes);r.responseCopied=uint32_t(bytes<sizeof(r.response)?bytes:sizeof(r.response));
        const auto data=static_cast<const uint8_t*>(p);
        for(unsigned i=0;i<r.responseCopied;++i)r.response[i]=data[i];
    }
    void begin(uint32_t command,uint32_t queue,uint32_t slot) {
        residency.beginCommand(command,queue,slot);
        if(active<count && commands[active].command==command && commands[active].slot==Invalid){commands[active].queue=queue;commands[active].slot=slot;}
    }
};
}
