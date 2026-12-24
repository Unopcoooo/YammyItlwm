// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "ResourceWire.hpp"
#ifdef AIRPORT_VTD
// Called only at the native command publication/completion boundary in the gate.
// Observation cannot authorize resources or change a command, error or response.
void ItlIwm::awdlCoexistResourceInvalidate() {
    if(!getMainWorkLoop()->inGate() || !awdlProbeEnabled)return;
    awdlCoexistResources.invalidate(uint32_t(com.sc_generation),dmaEpoch);
    awdlCoexistAcks.invalidate();
    awdlListenerStation.invalidate();
    if(awdlProbeCounters)awdlProbeCounters->coexistence.publish(awdlCoexistResources.snapshot());
}
ItlP2p::CoexistenceObserver::Token ItlIwm::awdlCoexistResourceBegin(const iwm_host_cmd *cmd,uint32_t queue,uint32_t slot) {
    using O=ItlP2p::CoexistenceObserver;
    if(awdlProbeEnabled && getMainWorkLoop()->inGate() &&
       awdlListenerContextTrace.permission.thread==reinterpret_cast<uintptr_t>(current_thread()))
        awdlListenerContextTrace.permission.begin(cmd,queue,slot,uint32_t(com.sc_generation),dmaEpoch);
    if(awdlProbeEnabled && getMainWorkLoop()->inGate() && cmd &&
       awdlSharedMacResources.scopedThread(reinterpret_cast<uintptr_t>(current_thread())))
        awdlListenerContextTrace.begin(cmd->id,queue,slot);
    if(!awdlProbeEnabled || !getMainWorkLoop()->inGate() || dmaDetaching || !cmd ||
       (cmd->id!=IWM_PHY_CONTEXT_CMD && cmd->id!=IWM_MAC_CONTEXT_CMD && cmd->id!=IWM_BINDING_CONTEXT_CMD))return O::Token();
    ItlP2p::ResourceCommand c;uint32_t detail=0;O::Token t;
    if(cmd->len[1] || !ItlP2p::decodeResourceWire(cmd->id,cmd->data[0],cmd->len[0],c,detail))
        awdlCoexistResources.undecodable(uint32_t(com.sc_generation),dmaEpoch);
    else t=awdlCoexistResources.begin(c,uint32_t(com.sc_generation),dmaEpoch);

    if(t.receipt.valid() && !(cmd->flags&IWM_CMD_ASYNC) &&
       (cmd->id==IWM_MAC_CONTEXT_CMD || cmd->id==IWM_PHY_CONTEXT_CMD) &&
       awdlCoexistAcks.arm(t.receipt.ticket,uint32_t(com.sc_generation),dmaEpoch,cmd->id,queue,slot)) {
        t.queue=queue;t.slot=slot;
    }
    if(awdlProbeCounters)awdlProbeCounters->coexistence.publish(awdlCoexistResources.snapshot());
    return t;
}
void ItlIwm::awdlCoexistResourceAck(const iwm_rx_packet *pkt,size_t bytes) {
    static_assert(IWM_TX_RING_COUNT==256,"resource ACK tracks physical command slots");
    if(!awdlProbeEnabled || !getMainWorkLoop()->inGate() || dmaDetaching || !pkt ||
       bytes<sizeof(*pkt) || uint32_t(com.cmdqid)>=IWM_MAX_QUEUES || pkt->hdr.qid!=com.cmdqid ||
       !com.txq[com.cmdqid].data[pkt->hdr.idx].commandPending)return;
    awdlListenerContextTrace.permission.reply(pkt,bytes,uint32_t(com.sc_generation),dmaEpoch);
    awdlListenerContextTrace.reply(pkt->hdr.code,pkt->hdr.qid,pkt->hdr.idx,uint32_t(com.sc_generation),dmaEpoch,pkt,bytes);
    const bool empty=bytes==sizeof(*pkt) && iwm_rx_packet_payload_len(pkt)==0 &&
        !(pkt->hdr.flags&IWM_CMD_FAILED_MSK) && pkt->hdr.flags==0;
    if(awdlCoexistAcks.observe(uint32_t(com.sc_generation),dmaEpoch,pkt->hdr.qid,pkt->hdr.idx,
        pkt->hdr.code,empty)) {
        awdlCoexistResources.replyObserved(pkt->hdr.code,uint32_t(bytes),pkt->hdr.flags);
        if(awdlProbeCounters)awdlProbeCounters->coexistence.publish(awdlCoexistResources.snapshot());
    }
}
void ItlIwm::awdlCoexistResourceFinish(const ItlP2p::CoexistenceObserver::Token &t,
                                     const iwm_host_cmd *cmd,int error) {
    if(!t.receipt.valid() || !getMainWorkLoop()->inGate())return;
    using C=ItlP2p::Completion;C result=C::Ambiguous;
    const bool ack=awdlCoexistAcks.finish(t.receipt.ticket,uint32_t(com.sc_generation),dmaEpoch,t.queue,t.slot);
    if(!error && !(cmd->flags&IWM_CMD_ASYNC)) {
        if(cmd->flags&IWM_CMD_WANT_RESP) {
            const auto pkt=cmd->resp_pkt;
            if(pkt && cmd->resp_pkt_len>=sizeof(*pkt)+sizeof(iwm_cmd_response) &&
               !(pkt->hdr.flags&IWM_CMD_FAILED_MSK) &&
               iwm_rx_packet_payload_len(pkt)==sizeof(iwm_cmd_response)) {
                uint32_t status;memcpy(&status,pkt->data,sizeof(status));
                if(le32toh(status)==0)result=C::StatusAccepted;
            }
        } else result=ack?C::FirmwareAck:C::NativeCompleted;
    }
    awdlCoexistResources.finish(t,uint32_t(com.sc_generation),dmaEpoch,result);
    awdlSharedInventoryPreflight();
    if(awdlProbeCounters)awdlProbeCounters->coexistence.publish(awdlCoexistResources.snapshot());
}
#endif
