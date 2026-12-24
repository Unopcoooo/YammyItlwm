// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "ResourceWire.hpp"
#ifdef AIRPORT_VTD
// C9 observes/guards only station2 and queue2; ordinary STA/AUX commands retain their path.
bool ItlIwm::awdlListenerStationCommandAllowed(const iwm_host_cmd *cmd) {
    const auto p=static_cast<const uint8_t*>(cmd->data[0]);const size_t n=cmd->len[0];
    const auto &t=awdlListenerContextTrace.state.ticket;
    const bool owner=awdlSharedMacResources.scopedThread(reinterpret_cast<uintptr_t>(current_thread()));
    const bool held=awdlListenerStation.owns(t);
    bool target=false,peer=false;
    if(cmd->id==IWM_ADD_STA){
        if(!p || cmd->len[1] || (n!=sizeof(struct iwm_add_sta_cmd) && n!=sizeof(iwm_add_sta_cmd_v7))){
            if(held)return false;awdlListenerStation.foreignStationMutation();return !owner;}
        uint32_t mac;memcpy(&mac,p+offsetof(struct iwm_add_sta_cmd,mac_id_n_color),4);
        peer=p[offsetof(struct iwm_add_sta_cmd,sta_id)]==IWM_AWDL_PEER_STA;
        target=(held && peer) || p[offsetof(struct iwm_add_sta_cmd,sta_id)]==2 || (held && le32toh(mac)==t.mac);
    } else if(cmd->id==IWM_REMOVE_STA){
        if(!p || cmd->len[1] || n!=sizeof(struct iwm_rm_sta_cmd)){
            if(held)return false;awdlListenerStation.foreignStationMutation();return !owner;}
        peer=p[offsetof(struct iwm_rm_sta_cmd,sta_id)]==IWM_AWDL_PEER_STA;
        target=(held && peer) || p[offsetof(struct iwm_rm_sta_cmd,sta_id)]==2;
    } else {
        if(!p || cmd->len[1] || n!=sizeof(iwm_scd_txq_cfg_cmd)){
            if(held)return false;awdlListenerStation.foreignQueueMutation();return !owner;}
        const auto &q=*static_cast<const iwm_scd_txq_cfg_cmd*>(cmd->data[0]);
        peer=q.scd_queue==IWM_AWDL_AGG_QUEUE || q.scd_queue==IWM_AWDL_PEER_QUEUE || q.sta_id==IWM_AWDL_PEER_STA;
        if(held && peer && ((q.scd_queue!=IWM_AWDL_PEER_QUEUE && q.scd_queue!=IWM_AWDL_AGG_QUEUE) || q.sta_id!=IWM_AWDL_PEER_STA))return false;
        if(q.scd_queue==2 || q.sta_id==2 || (held && peer)){
            if(!held){awdlListenerStation.foreignQueueMutation();return !owner;}
            target=true;
        } else return !owner;
    }
    if(!target)return !owner;
    if(peer && held && (awdlListenerContextTrace.peerLane.serial!=t.serial ||
       !awdlListenerStation.confirmedPresent(t)))return false;
    if(cmd->id==IWM_REMOVE_STA && !peer && held && !awdlListenerStation.queueClear())return false;
    if(!held){awdlListenerStation.foreignStationMutation();return !owner;}
    const auto &trace=awdlListenerContextTrace;
    if(!owner || !awdlSharedMacResources.current(t,awdlCoexistResources.view(),uint32_t(com.sc_generation),dmaEpoch) ||
       trace.active>=trace.count)return false;
    const auto mac=awdlCoexistResources.view().get(ItlP2p::ResourceKind::Mac,t.mac&255);
    const auto binding=awdlCoexistResources.view().binding(t.binding&255);bool member=false;
    for(auto id:binding.macs)if(id==t.mac)member=true;
    if(!mac || !ItlP2p::knownMacFact(*mac) || mac->presence!=ItlP2p::Presence::Present ||
       mac->command.context!=t.mac || mac->command.role!=t.role || mac->command.tsf!=t.tsf ||
       !binding.known || !binding.present || binding.phy!=t.phy || !member)return false;
    const auto &expected=trace.commands[trace.active];
    return expected.command==cmd->id && expected.flags==cmd->flags && expected.length==n && !cmd->len[1] &&
        !memcmp(expected.payload,p,n);
}
// Called at the native helper entry, before software pointers or hardware are written.
bool ItlIwm::awdlListenerQueueOwner(int sta,int qid,int fifo,int ssn,int tid,int agg) {
    static_assert(IWM_FRAME_LIMIT==64 && IWM_MAX_TID_COUNT==8,"native monitor queue geometry");
    const bool qos=qid==IWM_AWDL_AGG_QUEUE;
    if((qos || qid==IWM_AWDL_PEER_QUEUE) && sta==IWM_AWDL_PEER_STA){
        const auto &trace=awdlListenerContextTrace;const auto &t=trace.state.ticket;
        if(!getMainWorkLoop()->inGate() || dmaDetaching || trace.action!=14 ||
           (qos ? trace.peerLane.phase!=ItlP2p::ListenerContextTrace::PeerLane::Ready || trace.peerLane.txBa.phase!=ItlAwdl::PeerTxBa::Configuring : trace.peerLane.phase!=ItlP2p::ListenerContextTrace::PeerLane::Configuring) ||
           trace.peerLane.serial!=t.serial || trace.active>=trace.count || ssn<0 || ssn>=(qos?4096:IWM_TX_RING_COUNT) ||
           tid!=(qos?0:IWM_MAX_TID_COUNT) || agg!=int(qos) || fifo!=IWM_TX_FIFO_BE)return false;
        const auto &r=trace.commands[trace.active];const auto &ring=com.txq[qid];
        if(!ring.desc || !ring.cmd || !com.sched_dma.vaddr || ring.queued || ring.cur!=(ssn&255) || ring.tail!=(ssn&255) ||
           r.command!=IWM_SCD_QUEUE_CFG || r.length!=sizeof(iwm_scd_txq_cfg_cmd))return false;
        iwm_scd_txq_cfg_cmd wire={};wire.sta_id=sta;wire.scd_queue=qid;wire.tid=tid;wire.enable=1;wire.aggregate=agg;
        wire.window=IWM_FRAME_LIMIT;wire.tx_fifo=fifo;wire.ssn=htole16(uint16_t(ssn));
        iwm_host_cmd cmd={};cmd.id=IWM_SCD_QUEUE_CFG;cmd.data[0]=&wire;cmd.len[0]=sizeof(wire);
        return awdlListenerStationCommandAllowed(&cmd);
    }
    if(!getMainWorkLoop()->inGate() || dmaDetaching || sta!=2 || qid!=2 || fifo!=(awdlListenerContextTrace.state.ticket.role==6?3:1) || ssn<0 || ssn>=IWM_TX_RING_COUNT || tid!=8 || agg)return false;
    auto &trace=awdlListenerContextTrace;const auto &t=trace.state.ticket;
    if((trace.action!=8 && trace.action!=9 && trace.action!=10 && trace.action!=11 && trace.action!=12 && trace.action!=13 && trace.action!=14) || trace.active>=trace.count || !awdlListenerStation.setupQueueReady(t))return false;
    const auto &r=trace.commands[trace.active];auto wanted=ItlP2p::listenerQueueCommand(true,t.role);wanted.ssn=htole16(uint16_t(ssn));
    if(r.command!=IWM_SCD_QUEUE_CFG || r.length!=sizeof(wanted) || memcmp(r.payload,&wanted,sizeof(wanted)))return false;
    const auto &q=com.txq[2];if(!q.desc || !q.cmd || !com.sched_dma.vaddr || q.queued || q.cur!=ssn || q.cur!=q.tail)return false;
    for(unsigned i=0;i<IWM_TX_RING_COUNT;++i)if(q.data[i].m || q.data[i].in || q.data[i].commandPending)return false;
    iwm_host_cmd cmd={};cmd.id=IWM_SCD_QUEUE_CFG;cmd.data[0]=&wanted;cmd.len[0]=sizeof(wanted);
    return awdlListenerStationCommandAllowed(&cmd) && awdlListenerStation.beginQueue(t);
}
// Called after gate routing, BEFORE command/register writes.
bool ItlIwm::awdlSharedCommandAllowed(const iwm_host_cmd *cmd) {
    if(!getMainWorkLoop()->inGate())return false;
    if(cmd && cmd->id==IWM_TXPATH_FLUSH && awdlSharedMacResources.protectedResources()) {
        const auto &e=awdlListenerContextTrace.residency;
        const auto thread=reinterpret_cast<uintptr_t>(current_thread());
        const bool scoped=awdlSharedMacResources.scopedThread(thread);
        const bool ownQueue=!cmd->data[0] || cmd->len[0]!=8 || cmd->len[1] ||
            (ItlP2p::ListenerTimeEvent::read(static_cast<const uint8_t*>(cmd->data[0]))&((1u<<2)|(1u<<IWM_AWDL_PEER_QUEUE)|(1u<<IWM_AWDL_AGG_QUEUE)));
        if(scoped || ownQueue)return !dmaDetaching && scoped && awdlListenerStation.owns(e.ticket) &&
            awdlSharedMacResources.current(e.ticket,awdlCoexistResources.view(),uint32_t(com.sc_generation),dmaEpoch) &&
            e.permitsFlush(cmd,awdlListenerContextTrace.state.ticket,thread);
    }
    if(cmd && cmd->id==IWM_TIME_EVENT_CMD) {
        const auto &e=awdlListenerContextTrace.residency;
        const auto thread=reinterpret_cast<uintptr_t>(current_thread());
        const bool scoped=awdlSharedMacResources.scopedThread(thread);
        const auto &ticket=awdlListenerContextTrace.state.ticket;
        const bool leasedMac=cmd->data[0] && cmd->len[0]>=4 && awdlSharedMacResources.owns(ticket) &&
            ItlP2p::ListenerTimeEvent::read(static_cast<const uint8_t*>(cmd->data[0]))==ticket.mac;
        if(scoped || leasedMac)return !dmaDetaching && scoped &&
            awdlListenerStation.confirmedPresent(e.ticket) &&
            awdlSharedMacResources.current(e.ticket,awdlCoexistResources.view(),uint32_t(com.sc_generation),dmaEpoch) &&
            e.permits(cmd,awdlListenerContextTrace.state.ticket,thread);
    }
    if(cmd && cmd->id==IWM_MCC_UPDATE_CMD &&
       awdlListenerContextTrace.permission.thread==reinterpret_cast<uintptr_t>(current_thread()))
        return !dmaDetaching && !awdlIbssExclusive.ownsRadio &&
            (!awdlSharedMacResources.protectedResources() || (awdlListenerContextTrace.action==14 &&
              awdlSharedNativeCurrent() && !awdlListenerContextTrace.residency.blocked())) &&
            awdlListenerContextTrace.permission.permits(cmd,uint32_t(com.sc_generation),dmaEpoch);
    if(cmd && (cmd->id==IWM_ADD_STA || cmd->id==IWM_REMOVE_STA || cmd->id==IWM_SCD_QUEUE_CFG))
        return !dmaDetaching && awdlListenerStationCommandAllowed(cmd);
    if(cmd && cmd->id==IWM_LQ_CMD && cmd->data[0] && cmd->len[0] &&
       *static_cast<const uint8_t*>(cmd->data[0])==IWM_AWDL_PEER_STA && awdlSharedMacResources.protectedResources()){
        const auto &trace=awdlListenerContextTrace;const auto &t=trace.state.ticket;
        if(dmaDetaching || cmd->len[0]!=sizeof(iwm_lq_cmd) || cmd->len[1] || cmd->flags ||
           trace.active>=trace.count || !awdlSharedMacResources.scopedThread(reinterpret_cast<uintptr_t>(current_thread())) ||
           !awdlSharedMacResources.current(t,awdlCoexistResources.view(),uint32_t(com.sc_generation),dmaEpoch) ||
           trace.peerLane.serial!=t.serial || trace.peerLane.txBa.phase!=ItlAwdl::PeerTxBa::Configuring)return false;
        const auto &record=trace.commands[trace.active];
        return record.command==cmd->id && record.length==cmd->len[0] && !memcmp(record.payload,cmd->data[0],record.length);
    }
    if(cmd && cmd->id==IWM_POWER_TABLE_CMD && awdlListenerContextTrace.power.held()){
        const auto &trace=awdlListenerContextTrace;const auto &t=trace.state.ticket;
        if(dmaDetaching || !cmd->data[0] || cmd->len[1] || cmd->len[0]!=sizeof(iwm_device_power_cmd) || cmd->flags ||
           !awdlSharedMacResources.scopedThread(reinterpret_cast<uintptr_t>(current_thread())) ||
           !awdlSharedMacResources.current(t,awdlCoexistResources.view(),uint32_t(com.sc_generation),dmaEpoch) || trace.active>=trace.count)return false;
        const auto &c=*static_cast<const iwm_device_power_cmd*>(cmd->data[0]);const auto &r=trace.commands[trace.active];
        return !c.reserved && trace.power.permits(t,le16toh(c.flags)) && r.command==cmd->id && r.length==sizeof(c) && !memcmp(r.payload,&c,sizeof(c));
    }
    if(!awdlSharedMacResources.protectedResources())return true;
    if(dmaDetaching || !cmd)return false;
    const auto thread=reinterpret_cast<uintptr_t>(current_thread());
    if(cmd->id!=IWM_PHY_CONTEXT_CMD && cmd->id!=IWM_MAC_CONTEXT_CMD && cmd->id!=IWM_BINDING_CONTEXT_CMD)
        return !awdlSharedMacResources.scopedThread(thread);
    ItlP2p::ResourceCommand c;uint32_t detail;
    if(cmd->len[1] || !ItlP2p::decodeResourceWire(cmd->id,cmd->data[0],cmd->len[0],c,detail))return false;
    const auto &stationTicket=awdlListenerContextTrace.state.ticket;
    if(awdlListenerStation.blocks(stationTicket) &&
       ((c.kind==ItlP2p::ResourceKind::Mac && (c.context&255)==(stationTicket.mac&255)) ||
        (c.kind==ItlP2p::ResourceKind::Binding && (c.context&255)==(stationTicket.binding&255)) ||
        (c.kind==ItlP2p::ResourceKind::Phy && (c.context&255)==(stationTicket.phy&255)))){
        const auto &trace=awdlListenerContextTrace;
        if(trace.action!=14 || awdlSharedNative.ticket.serial!=stationTicket.serial ||
           !awdlSharedMacResources.scopedThread(thread) || trace.active>=trace.count || !awdlSharedScanQuiet())return false;
        const auto &q=com.txq[IWM_AWDL_PEER_QUEUE];const auto &lane=trace.peerLane;
        const bool filter=c.kind==ItlP2p::ResourceKind::Mac && c.action==2 && c.context==stationTicket.mac &&
            lane.serial==stationTicket.serial && lane.phase==ItlP2p::ListenerContextTrace::PeerLane::Ready &&
            awdlListenerStation.confirmedPresent(stationTicket) && !q.queued && q.cur==q.tail && lane.filter.permits(cmd);
        if(!filter && (!awdlSharedNative.retuning || !awdlListenerStation.suspended(stationTicket)))return false;
        const auto &record=trace.commands[trace.active];
        if(record.command!=cmd->id || record.flags!=cmd->flags || record.length!=cmd->len[0] ||
           memcmp(record.payload,cmd->data[0],cmd->len[0]))return false;
    }
    return awdlSharedMacResources.permits(c,awdlCoexistResources.view(),uint32_t(com.sc_generation),dmaEpoch,thread);
}
// Invoked only after existing SW reset, busmaster-off, RX and every TX ring reset.
void ItlIwm::awdlSharedHardwareStopped() {
    if(!getMainWorkLoop()->inGate() || !awdlSharedMacResources.protectedResources() ||
       !com.sc_pcitag || (com.sc_pcitag->configRead16(kIOPCIConfigCommand)&kIOPCICommandBusMaster))return;
    awdlListenerContextTrace.peerLane.clearBa();
    // The peer cache is larger than a kernel stack frame. Its idle state is all zero.
    static_assert(ItlP2p::ListenerContextTrace::PeerLane::Empty==0,"zero peer state");
    memset(&awdlListenerContextTrace.peerLane,0,sizeof(awdlListenerContextTrace.peerLane));
    awdlListenerStation.hardwareStopped(dmaEpoch);
    awdlListenerContextTrace.power.hardwareStopped(dmaEpoch);
    awdlListenerContextTrace.residency.hardwareStopped(dmaEpoch);
    for(unsigned i=0;i<4;++i) {
        const auto t=awdlSharedMacResources.ticket(i);
        if(t.valid())awdlSharedMacResources.hardwareStopped(t,t.generation,t.dmaEpoch,
            uint32_t(com.sc_generation),dmaEpoch,true);
    }
}
// Kernel-only MAC/TSF bookkeeping; this does not create a firmware MAC or enable RF.
bool ItlIwm::awdlSharedReserveMac(unsigned binding,uint32_t mac,unsigned tsf,ItlP2p::SharedMacResources::Ticket &out,uint32_t role) {
    if(!getMainWorkLoop()->inGate() || awdlSharedMacResources.owns(out))return false;
    out={};
    if(!awdlProbeEnabled || dmaDetaching || awdlIbssExclusive.ownsRadio ||
       !awdlCoexistResources.initialInventoryReady())return false;
    const ItlIbssExclusiveTransport stationHealth{this};
    if(!stationHealth.administrativelyUp() || !stationHealth.associatedAndAuthorized() ||
       (com.sc_flags&(IWM_FLAG_HW_ERR|IWM_FLAG_RFKILL|IWM_FLAG_SHUTDOWN|
          IWM_FLAG_SCANNING|IWM_FLAG_BGSCAN|IWM_FLAG_TE_ACTIVE)))return false;
    const auto &l=awdlCoexistResources.view();const auto b=l.binding(binding);
    if(!b.known || !b.present)return false;
    bool station=false;
    for(auto id:b.macs)if(id!=ItlP2p::Invalid) {
        const auto f=l.get(ItlP2p::ResourceKind::Mac,id&255);
        if(f && ItlP2p::knownMacFact(*f) && f->presence==ItlP2p::Presence::Present &&
           f->command.context==id && f->command.role==IWM_FW_MAC_TYPE_BSS_STA)station=true;
    }
    if(!station)return false;
    out=awdlSharedMacResources.reserve(l,uint32_t(com.sc_generation),dmaEpoch,binding,mac,tsf,role);
    return out.valid();
}
bool ItlIwm::awdlSharedReleaseMac(const ItlP2p::SharedMacResources::Ticket &t) {
    return getMainWorkLoop()->inGate() && !awdlListenerContextTrace.power.held() && awdlSharedMacResources.release(t,
        awdlCoexistResources.view(),uint32_t(com.sc_generation),dmaEpoch);
}
void ItlIwm::awdlSharedInventoryPreflight() {
    if(!getMainWorkLoop()->inGate() || !awdlCoexistResources.preflightPending() ||
       awdlSharedMacResources.protectedResources())return;
    ItlP2p::SharedMacResources::Ticket ticket;
    if(!awdlSharedReserveMac(0,1,1,ticket))return;
    // No gate release, firmware command, station, queue or DMA operation in this preflight.
    awdlCoexistResources.preflightFinished(awdlSharedMacResources.cancelUnused(ticket));
}
#endif
