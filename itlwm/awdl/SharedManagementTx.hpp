// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string.h>
#include "ListenerHtRate.hpp"
#include "PeerRxBa.hpp"
#include "AuxTx.hpp"
#include "ActionBuilder.hpp"
namespace ItlP2p {
// A transport probe, not an AWDL schedule, service advertisement or peer claim.
struct SharedManagementTx {
    enum AdmissionError : unsigned { ScanDeferred=134, InvalidFrame=135, ResourceChanged=136, StationChanged=137, SourceChanged=138, RoleChanged=139, ChannelDenied=140, PeerLaneChanged=141, AggregateRateChanged=142 };
    struct SchedulerSample {
        uint64_t atNs=0,dmaBefore=0,dmaAfter=0;
        uint32_t result=0,generationBefore=0,generationAfter=0;
        uint32_t writePointer=0,readPointer=0,queueStatus=0,enableControl=0,active=0,descriptorBaseMatches=0;
        uint32_t hostCur=0,hostTail=0,hostQueued=0;
        uint32_t memoryError=0,context[2]={},txStatus[4]={},ratidWord=0,flowStatus=0,flowTrb[8]={};
    uint32_t gp2=0,txfact=0,gpControl=0,fhConfig=0,fhCredit=0,fhError=0;
    } scheduler[4];
    uint32_t validAntenna=0,nonSharedAntenna=0,selectedAntenna=0,antennaPolicy=0;
    uint32_t residencyUid=0,residencyFragment=0,residencyRevoked=0,residencyCompletion=0,residencyWitnessGp2=0;
    uint32_t residencyReceiveRequired=1,residencyEventScope=0;
    uint64_t residencyWitnessNs=0;
    uint64_t freshDeadlineNs=0,btNs=0,flushSubmittedNs=0,txRxFirstNs=0,txRxLastNs=0;
    uint32_t txRxCount=0,txRxChannel=0,txRxIndex=0,txRxGp2=0,btBytes=0;
    uint8_t btRaw[64]={};
    static uint8_t managementAntenna(uint8_t valid,uint8_t nonShared,bool preferred){
        if(preferred)return nonShared && !(nonShared&(nonShared-1)) && (valid&nonShared)==nonShared?nonShared:0;
        return uint8_t(valid&uint8_t(-valid));
    }
    ItlAwdl::AuxTxOwnership owner;
    uint64_t dma=0,serial=0,submittedNs=0,completedNs=0;
    uint32_t channel=0,status=0,error=0,replies=0,reclaimed=0,stopReclaimed=0;
    uint16_t frameBytes=40,frameControl=0xd0;
    uint16_t requestedRate=0,qosSequence=0;
    uint32_t aggregateRate=0;
    bool baAcknowledged=false,baRetired=false,prefixRetired=false;uint8_t maxRetireAdvance=1;
    bool dataLaneChangedBeforeSubmit()const{
        return (error==PeerLaneChanged || error==AggregateRateChanged) &&
            !owner.attempted && !owner.pending && !submittedNs;
    }
    bool baCompletion()const{return owner.queue==19 && baRetired && responseBytes==sizeof(iwm_rx_packet)+sizeof(iwm_ba_notif);}
    bool coveredByBa(const iwm_ba_notif &ba)const{
        const unsigned bit=(qosSequence-(le16toh(ba.seq_ctl)>>4))&4095;
        const auto bits=reinterpret_cast<const uint8_t*>(&ba.bitmap);
        return bit<64 && (bits[bit/8]&(1u<<(bit%8)));
    }
    bool baProgress(const iwm_rx_packet *p,unsigned oldest,unsigned count){
        if(!owner.pending || owner.queue!=19 || !count || count>ItlAwdl::PeerTxBa::MaxInFlight ||
           ((qosSequence-oldest)&4095)>=count || (qosSequence&255)!=owner.index)return false;
        if(!p || p->hdr.code!=IWM_BA_NOTIF || p->hdr.flags || iwm_rx_packet_payload_len(p)!=sizeof(iwm_ba_notif))return false;
        const auto &ba=*reinterpret_cast<const iwm_ba_notif*>(p->data);
        const unsigned end=le16toh(ba.scd_ssn),distance=(end-oldest)&4095;
        if(ba.sta_id!=5 || ba.tid || le16toh(ba.scd_flow)!=19 || end>=4096 || distance>count ||
           (le16toh(ba.seq_ctl)&15) || ba.txed_2_done>ba.txed)return false;
        if(coveredByBa(ba))baAcknowledged=true;
        if(((qosSequence-oldest)&4095)>=distance || baRetired)return false;
        baRetired=true;responseBytes=sizeof(iwm_rx_packet)+sizeof(ba);memcpy(response,p,responseBytes);return true;
    }
    void completeBa(uint64_t at){
        status=baAcknowledged?IWM_TX_STATUS_SUCCESS:IWM_TX_STATUS_FAIL_LONG_LIMIT;
        ++replies;++reclaimed;completedNs=at;owner.complete(owner.generation,owner.queue,owner.index);
    }
    bool shortRefill=false;
    bool residentUpload=false,residentFeedback=false;
    uint8_t requestedVhtMcs=0; // Zero selects the HT retry table.
    uint8_t response[64]={};uint32_t responseBytes=0;
    uint64_t rxSeen=0,laneSeen=0,laneRejected=0,lastRxNs=0,lastLaneNs=0;
    uint32_t lastRxQueue=0,lastRxSlot=0,lastLaneGeneration=0,lastLaneBytes=0;
    uint64_t lastLaneDma=0;
    uint8_t firstLane[64]={},lastLane[64]={};uint32_t firstLaneBytes=0;
    static bool controlTimestampCurrent(const uint8_t *frame,size_t bytes,uint32_t gp2) {
        return frame && bytes>40 && bytes<=2304 && uint32_t(gp2-ItlAwdl::actionRead32(frame+32))<=2000;
    }
    static bool peerBaCommand(unsigned queue,uint16_t control,unsigned bytes){
        return queue==18 && control==0xd0 && (bytes==30 || bytes==33);
    }
    bool begin(uint32_t generation,uint64_t epoch,uint64_t ticket,unsigned slot,uint64_t now,uint16_t bytes=40,uint16_t control=0xd0,unsigned queue=2) {
        const bool ba=peerBaCommand(queue,control,bytes);
        if((queue!=2 && ((queue!=18 || (control!=8 && !ba)) && (queue!=19 || control!=8))) || !generation || !epoch || !ticket || slot>=256 || (bytes<40 && !ba) || bytes>2304 || (control!=0xd0 && control!=8) || (control==8 && bytes<80) || !owner.attempt())return false;
        dma=epoch;serial=ticket;submittedNs=now;frameBytes=bytes;frameControl=control;
        return owner.submit(generation,queue,slot,now+2000000000ULL);
    }
    bool directedMi()const {return owner.queue==2 && frameControl==0xd0 && frameBytes>40 && requestedRate;}
    bool wireMatches(const iwm_rx_packet *p)const {
        if(!p || p->hdr.qid!=owner.queue || p->hdr.idx!=owner.index ||
           p->hdr.code!=IWM_TX_CMD || p->hdr.flags)return false;
        const size_t bytes=sizeof(iwm_tx_resp)+sizeof(iwm_agg_tx_status)+sizeof(uint32_t);
        if(iwm_rx_packet_payload_len(p)!=bytes)return false;
        const auto tx=reinterpret_cast<const iwm_tx_resp*>(p->data);
        if(owner.queue==18 && tx->ra_tid!=((5u<<4)|8))return false;
        const bool qos=owner.queue==19;
        if(qos && (tx->ra_tid!=(5u<<4) || le16toh(tx->seq_ctl)!=(qosSequence<<4)))return false;
        if(tx->frame_count!=1 || le16toh(tx->byte_cnt)!=frameBytes+(qos?2:0))return false;
        // API 46 can report the on-air Retry bit for an ACK-requested data frame.
        constexpr uint16_t retryBit=0x0800;
        const uint16_t reportedControl=le16toh(tx->frame_ctrl);
        const auto actualControl=qos?0x88:frameControl;
        if(reportedControl!=actualControl &&
           !(((requestedRate && frameControl==8) || directedMi() || peerBaCommand(owner.queue,frameControl,frameBytes)) && reportedControl==(actualControl|retryBit)))return false;
        const auto ssn=p->data+sizeof(iwm_tx_resp)+sizeof(iwm_agg_tx_status);
        if(qos){
            unsigned advance=((ssn[0]|(uint32_t(ssn[1])<<8))-qosSequence)&4095;
            return advance>=1 && advance<=maxRetireAdvance;
        }
        return uint32_t(ssn[0])==((owner.index+1)&255);
    }
    bool responseMatches(const iwm_rx_packet *p,uint32_t generation,uint64_t epoch,uint64_t ticket)const {
        return p && epoch==dma && ticket==serial && owner.matches(generation,p->hdr.qid,p->hdr.idx) && wireMatches(p);
    }
    bool reclaimedResponseCurrent(uint32_t generation,uint64_t epoch,uint64_t ticket)const {
        return owner.attempted && !owner.pending && owner.phase==ItlAwdl::AuxTxPhase::Completed &&
            owner.generation==generation && (owner.queue==2 || ((owner.queue==18 || owner.queue==19) && frameControl==8)) && owner.index<256 && epoch==dma && ticket==serial &&
            reclaimed==1 && replies==1 && !stopReclaimed && ((owner.queue==19 && prefixRetired) || baCompletion() || (responseBytes==8+sizeof(iwm_tx_resp)+sizeof(iwm_agg_tx_status)+sizeof(uint32_t) &&
            wireMatches(reinterpret_cast<const iwm_rx_packet*>(response)) &&
            status==le16toh(reinterpret_cast<const iwm_tx_resp*>(reinterpret_cast<const iwm_rx_packet*>(response)->data)->status[0].status)));
    }
    enum class AckResult { None, Acked, Missing, DirectDone, UnsupportedTid };
    AckResult ackResult(uint32_t generation,uint64_t epoch,uint64_t ticket)const {
        if(!requestedRate || !reclaimedResponseCurrent(generation,epoch,ticket))return AckResult::None;
        if(prefixRetired || baCompletion())return baAcknowledged?AckResult::Acked:AckResult::Missing;
        const auto &reply=*reinterpret_cast<const iwm_tx_resp*>(reinterpret_cast<const iwm_rx_packet*>(response)->data);
        constexpr uint32_t legacyRateMask=0x3ff|(1u<<26); // PLCP and the HT/CCK/VHT format bits.
        switch(status&IWM_TX_STATUS_MSK){
        case IWM_TX_STATUS_SUCCESS:
            // API46 echoes listener station 2 and management TID 8 in the q2 response.
            if(directedMi() && reply.ra_tid!=((2u<<4)|8u))return AckResult::None;
            if(ItlAwdl::listenerSisoHt(requestedRate))return AckResult::Acked;
            return (le32toh(reply.initial_rate)&legacyRateMask)==requestedRate?AckResult::Acked:AckResult::None;
        case IWM_TX_STATUS_FAIL_SHORT_LIMIT:
        case IWM_TX_STATUS_FAIL_LONG_LIMIT:
            return AckResult::Missing;
        case IWM_TX_STATUS_DIRECT_DONE:
            return AckResult::DirectDone;
        case IWM_TX_STATUS_FAIL_TID_DISABLE:
            return AckResult::UnsupportedTid;
        }
        return AckResult::None;
    }
    // Diagnostic snapshots never authorize completion or retirement.
    void observeResponse(const iwm_rx_packet *p,uint32_t generation,uint64_t epoch,uint64_t ticket,uint64_t now) {
        if(!p || !owner.pending)return;
        ++rxSeen;lastRxNs=now;lastRxQueue=p->hdr.qid;lastRxSlot=p->hdr.idx;
        if((p->hdr.qid&0x7f)!=owner.queue)return;
        ++laneSeen;if(!responseMatches(p,generation,epoch,ticket))++laneRejected;
        lastLaneNs=now;lastLaneGeneration=generation;lastLaneDma=epoch;
        lastLaneBytes=uint32_t(sizeof(iwm_rx_packet)+iwm_rx_packet_payload_len(p));
        const auto wire=reinterpret_cast<const uint8_t*>(p);
        const unsigned copied=lastLaneBytes<sizeof(lastLane)?lastLaneBytes:sizeof(lastLane);
        for(unsigned i=0;i<copied;++i)lastLane[i]=wire[i];
        if(laneSeen==1){firstLaneBytes=lastLaneBytes;for(unsigned i=0;i<copied;++i)firstLane[i]=wire[i];}
    }
    void completed(const iwm_rx_packet *p,uint64_t now) {
        const auto tx=reinterpret_cast<const iwm_tx_resp*>(p->data);
        status=le16toh(tx->status[0].status);++replies;++reclaimed;completedNs=now;
        responseBytes=uint32_t(sizeof(iwm_rx_packet)+iwm_rx_packet_payload_len(p));
        const auto data=reinterpret_cast<const uint8_t*>(p);
        for(unsigned i=0;i<responseBytes && i<sizeof(response);++i)response[i]=data[i];
        owner.complete(owner.generation,owner.queue,owner.index);
    }
};
}
