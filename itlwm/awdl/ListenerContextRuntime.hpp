// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "ListenerContextTrace.hpp"
#ifdef AIRPORT_VTD
#include "SharedManagementTxRuntime.hpp"
#include "MccChannelProfile.hpp"
#include "NativePeerRegistration.hpp"
extern bool ItlSharedNativeWindowMatches(uintptr_t,uint16_t,unsigned);
extern bool ItlSharedNativeVisitMask(uintptr_t,unsigned,uint16_t &,uint16_t *idle=nullptr);
extern bool ItlSharedNativeControlBusy(OSObject *);
extern IOReturn ItlSharedNativeControlSubmit(OSObject *,uint64_t);
static bool feedNativeAwdlPeer(mbuf_t,size_t,int,int);
void ItlIwm::awdlFeedSharedPeer(const void *wire,const ItlAwdl::RawRxMetadata &metadata){
    const auto length=metadata.length;
    if(!awdlProbeCounters || length<=24 || length>4096)return;
    mbuf_t frame=nullptr;unsigned chunks=1;
    bool fed=false;
    if(!mbuf_allocpacket(MBUF_DONTWAIT,length,&chunks,&frame) && frame){
        if(!mbuf_next(frame) && mbuf_maxlen(frame)>=length){
            iwm_rx_mpdu_desc desc;
            static_assert(sizeof(desc)==48,"IWM MQ descriptor layout");
            memcpy(&desc,wire,sizeof(desc));
            ieee80211_rx_status status={};
            const int dbm=iwm_rxmq_get_signal_strength(&com,&status,metadata.rateFlags,&desc);
            mbuf_setlen(frame,length);mbuf_pkthdr_setlen(frame,length);
            memcpy(mbuf_data(frame),static_cast<const uint8_t*>(wire)+sizeof(desc),length);
            fed=feedNativeAwdlPeer(frame,length,metadata.channel,MIN(dbm,com.sc_ic.ic_max_rssi+IWM_MIN_DBM));
        }
        mbuf_freem(frame);
    }
    awdlProbeCounters->add(fed?ItlAwdlProbeCounters::NativePeerFeedOk:ItlAwdlProbeCounters::NativePeerFeedFail);
}
void ItlIwm::awdlSharedBtObservation(const void *wire,size_t bytes){
    auto p=itlSharedManagementTx;
    if(!wire || !bytes || !getMainWorkLoop()->inGate() || !p || p->hal!=this || !p->current())return;
    p->evidence.btNs=itlAwdlRocNowNs();p->evidence.btBytes=uint32_t(bytes);memcpy(p->evidence.btRaw,wire,MIN(bytes,sizeof(p->evidence.btRaw)));
}
void ItlIwm::awdlSharedTimeEventNotify(const void *wire,size_t bytes) {
    if(!getMainWorkLoop()->inGate() || dmaDetaching)return;
    auto &e=awdlListenerContextTrace.residency;
    const bool accepted=e.notify(wire,bytes,uint32_t(com.sc_generation),dmaEpoch,itlAwdlRocNowNs(),awdlNativeDiscovery.txCount);
    auto p=itlSharedManagementTx;
    if(e.count && p && p->hal==this && p->evidence.owner.pending && e.same(p->ticket)){
        if(e.events[e.count-1].phase==ItlP2p::ListenerTimeEvent::Ended)e.events[e.count-1].endWhilePending=1;
        if((p->evidence.residencyEventScope || p->evidence.residencyFragment) && !(p->evidence.residencyEventScope?e.eventSubmissionCurrent(p->evidence.residencyUid,p->evidence.residencyEventScope):
           e.submissionCurrent(p->evidence.residencyUid,p->evidence.residencyFragment,p->evidence.residencyReceiveRequired))){
            p->evidence.residencyRevoked=1;getMainCommandGate()->commandWakeup(p,false);
        }else if(e.events[e.count-1].endWhilePending)getMainCommandGate()->commandWakeup(p,false);
    }
    if(accepted){getMainCommandGate()->commandWakeup(&e,false);getMainCommandGate()->commandWakeup(&awdlListenerContextTrace.control,false);}

}
bool ItlIwm::awdlListenerRxWire(const void *wire,size_t bytes) {
    if(!awdlProbeEnabled || !getMainWorkLoop()->inGate() || dmaDetaching || awdlIbssExclusive.ownsRadio ||
       (!awdlCoexistResources.initialInventoryReady() && !awdlSharedMacResources.owns(awdlListenerContextTrace.state.ticket)))return false;
    auto &o=awdlListenerRx;
    const bool owned=awdlSharedMacResources.owns(awdlListenerContextTrace.state.ticket);
    // Uncertain command evidence must not disable quarantine while a lease may still exist.
    if(!owned && (o.generation!=uint32_t(com.sc_generation) || o.dma!=dmaEpoch))o.reset(uint32_t(com.sc_generation),dmaEpoch);
    auto metadata=ItlAwdl::decodeRawRx(wire,bytes,true);
    if(metadata.lengthValid && metadata.statusValid && (metadata.status&3)==3)
        metadata.length=ItlAwdl::nativeMifLength(static_cast<const uint8_t*>(wire)+48,metadata.length);
    if(awdlProbeCounters && metadata.channel==149 && metadata.descriptorValid && metadata.lengthValid &&
       metadata.statusValid && (metadata.status&3)==3 &&
       ItlIbss::apBeacon149(static_cast<const uint8_t*>(wire)+48,metadata.length,metadata.channel)){
        awdl149BeaconDma=dmaEpoch;
        awdl149BeaconChub=awdlProbeCounters->ibss.get(ItlIbss::ExperimentObservation::MccChubCount);
        awdl149BeaconGeneration=uint32_t(com.sc_generation);
    }
    auto pending=itlSharedManagementTx;
    if(metadata.descriptorValid && metadata.lengthValid && metadata.statusValid && (metadata.status&3)==3 && pending && pending->hal==this && pending->evidence.owner.pending && pending->current() &&
       awdlListenerContextTrace.residency.mayTransmit(pending->ticket,metadata.gp2,pending->evidence.residencyReceiveRequired)){
        auto &v=pending->evidence;const auto now=itlAwdlRocNowNs();if(!v.txRxCount)v.txRxFirstNs=now;
        ++v.txRxCount;v.txRxLastNs=now;v.txRxChannel=metadata.channel;v.txRxIndex=metadata.macPhyIndex;v.txRxGp2=metadata.gp2;
    }
    const bool quarantined=o.record(wire,bytes,metadata,owned);
    if(owned && metadata.descriptorValid && metadata.lengthValid && metadata.length>=20 &&
       metadata.statusValid && (metadata.status&3)==3 && (metadata.frameControl&~0x0800u)==0x84 &&
       awdlSharedNativeCurrent(true)){
        const auto raw=static_cast<const uint8_t*>(wire);const auto f=raw+48;
        auto &n=awdlSharedNative;auto &lane=awdlListenerContextTrace.peerLane;
        const auto ctrl=ItlAwdl::dataLe16(f+16);
        if((ctrl&0xffe)==4 && (ctrl>>12)<8 && !memcmp(f+4,n.local,6) && lane.matches(n.ticket.serial,f+10) &&
           metadata.channel==n.radioChannel && (metadata.macPhyIndex&15)==(n.ticket.mac&255) &&
           (metadata.macPhyIndex>>4)==(n.ticket.phy&255) && (metadata.status&IWM_RX_MPDU_RES_STATUS_SRC_STA_FOUND) &&
           (raw[15]&31)==IWM_AWDL_PEER_STA){
            const auto order=ItlP2p::ListenerTimeEvent::read(raw+16);auto *window=lane.rxBa[ctrl>>12];
            if(!window && ((order&IWM_RX_MPDU_REORDER_BAID_MASK)>>IWM_RX_MPDU_REORDER_BAID_SHIFT)==IWM_RX_REORDER_DATA_INVALID_BAID)
                lane.noteMissingBa(ctrl>>12,itlAwdlRocNowNs());
            if(window && window->installed && window->id==((order&IWM_RX_MPDU_REORDER_BAID_MASK)>>IWM_RX_MPDU_REORDER_BAID_SHIFT)){
                window->lastActivityNs=itlAwdlRocNowNs();
                window->bar(order&IWM_RX_MPDU_REORDER_NSSN_MASK,[&](const uint8_t *w,unsigned len){
                    awdlSharedNativeOrdered(w,len,ItlAwdl::decodeRawRx(w,len,true),window->modelEpoch);
                });
                return true;
            }
        }
    }
    if(!quarantined && owned && o.filterConfigured && metadata.descriptorValid && metadata.lengthValid &&
       metadata.statusValid && (metadata.status&3)==3 && metadata.length>=28 && bytes>=48 &&
       metadata.length<=bytes-48 && (metadata.frameControl&~0x0800u)==0xd0 && awdlSharedNativeCurrent(true)){
        const auto raw=static_cast<const uint8_t*>(wire);const auto frame=raw+48;
        const auto &n=awdlSharedNative;auto &lane=awdlListenerContextTrace.peerLane;
        if(!(raw[3]&0x20) && metadata.channel==n.radioChannel && (metadata.macPhyIndex&15)==(n.ticket.mac&255) &&
           (metadata.macPhyIndex>>4)==(n.ticket.phy&255) && lane.matchesBoundBaAction(frame,metadata.length,n.local,n.ticket.serial)){
            const auto at=uint32_t(itlAwdlRocNowNs()/1000000);
            lane.recordBaEvent(lane.AlternateBssid,frame[25]==2?frame[27]>>4:0,frame[25],frame+10,at);
            lane.observeBa(frame,metadata.length,n.local,n.ticket.serial,false,at);
            return true;
        }
    }
    if(quarantined && awdlSharedNativeCurrent(true)){
        const auto frame=static_cast<const uint8_t*>(wire)+48;auto &n=awdlSharedNative;
        const bool roc=metadata.channel==n.radioChannel && (metadata.macPhyIndex&15)==(n.ticket.mac&255) && (metadata.macPhyIndex>>4)==(n.ticket.phy&255);
        if(roc && metadata.length>=28 && frame[0]==0xd0 && frame[24]==3 && frame[25]<=2 &&
           !(static_cast<const uint8_t*>(wire)[3]&0x20)){
            const auto peer=ItlAwdl::peerTableFind(n.peers,frame+10);
            const bool fresh=peer && peer->hasSync && peer->hasChannels &&
                uint32_t(metadata.gp2-peer->lastSeenGp2)<=ItlAwdl::kPeerTimeoutUs;
            awdlListenerContextTrace.peerLane.observeBa(frame,metadata.length,n.local,n.ticket.serial,fresh,uint32_t(itlAwdlRocNowNs()/1000000));
        }
        if((frame[0]&0x0c)==8)awdlSharedNativeReceive(wire,bytes,metadata);
        else{ItlAwdl::Summary summary={};
            const bool valid=ItlAwdl::inspect(frame,metadata.length,summary)==ItlAwdl::Result::Valid;
            const bool home=valid&&summary.subtype==3&&awdlSharedMacResources.homeReceive(n.ticket,awdlCoexistResources.view(),uint32_t(com.sc_generation),dmaEpoch,metadata.channel,metadata.macPhyIndex);
            if(valid && (roc||home) && ItlAwdl::dataUnicast(frame+10) && memcmp(frame+10,n.local,6)){
                awdlSharedNative.observe(frame,metadata.length,metadata.gp2,itlAwdlRocNowNs());
                // Native peer presence can use an advertisement without a complete scheduling sample.
                if(n.bsdOpened)awdlFeedSharedPeer(wire,metadata);
            }
        }
    }
    auto &control=awdlListenerContextTrace.control;
    const auto &ticket=awdlListenerContextTrace.state.ticket;
    if(quarantined && control.current(uint32_t(com.sc_generation),dmaEpoch,itlAwdlRocNowNs()) &&
       awdlSharedMacResources.current(ticket,awdlCoexistResources.view(),uint32_t(com.sc_generation),dmaEpoch)){
        const auto now=itlAwdlRocNowNs();const auto frame=static_cast<const uint8_t*>(wire)+48;
        const bool roc=metadata.channel==control.radioChannel && (metadata.macPhyIndex&15)==(ticket.mac&255) && (metadata.macPhyIndex>>4)==(ticket.phy&255);
        ItlAwdl::Summary summary={};const bool mif=ItlAwdl::inspect(frame,metadata.length,summary)==ItlAwdl::Result::Valid && summary.subtype==3;
        const bool home=mif && ticket.role==6 && awdlSharedMacResources.homeReceive(ticket,awdlCoexistResources.view(),
            uint32_t(com.sc_generation),dmaEpoch,metadata.channel,metadata.macPhyIndex);
        const bool accepted=(roc || home) && control.observe(frame,metadata.length,uint32_t(com.sc_generation),dmaEpoch,metadata.gp2,now);
        if(mif)control.recordMif(frame,metadata.length,home?1:roc?2:0,accepted?0:(roc||home)?2:1,metadata.channel,metadata.macPhyIndex,metadata.gp2,now);
        if(accepted){
            if(home)control.recordWitness(frame,metadata.length,metadata.gp2,now,0,0);
            if(roc && awdlListenerContextTrace.residency.noteReceive(ticket,metadata.gp2,now)){
                const auto &lease=awdlListenerContextTrace.residency;
                control.recordWitness(frame,metadata.length,metadata.gp2,now,lease.uid(),lease.events[lease.count-1].fragmentSerial);
            }
            getMainCommandGate()->commandWakeup(&control,false);
        }
    }
    const bool independent=owned && ticket.separate && ticket.role==6 && (ticket.homePhy&255)!=(ticket.phy&255);
    const bool nativeData=o.nativeContextData(metadata,independent,ticket.mac,ticket.phy,control.radioChannel);
    if(nativeData){
        ItlP2p::ListenerRxCounts::add(o.nativeDataFrames);
        if(quarantined)ItlP2p::ListenerRxCounts::add(o.nativeCandidateFrames);
    }
    return quarantined || nativeData;
}
// IWM context-only adaptation of ForbiddenItlwm's LISTENER workflow, not its IWX transport.
struct ItlListenerContextTransport {
    ItlIwm *h;ItlSharedEndpoint endpoint;
    ieee80211_node *bss;
    const iwm_phy_ctxt *phy;
    uint32_t stationMac;
    uint8_t bssid[6];
    unsigned action=1;
    bool extendedNative=false,systemManaged=false,unassociated=false;
    unsigned targetChannel=149;
    bool probe149=false,native149=false,initialWide=false,preferWideDiscovery=false;
    explicit ItlListenerContextTransport(ItlIwm *owner):h(owner),endpoint((owner->awdlListenerContextTrace.action==13 || owner->awdlListenerContextTrace.action==14)) {
        auto n=reinterpret_cast<iwm_node*>(h->com.sc_ic.ic_bss);
        bss=h->com.sc_ic.ic_bss?ieee80211_ref_node(h->com.sc_ic.ic_bss):nullptr;phy=n?n->in_phyctxt:nullptr;
        stationMac=n?IWM_FW_CMD_ID_AND_COLOR(n->in_id,n->in_color):ItlP2p::Invalid;
        if(bss)memcpy(bssid,bss->ni_bssid,6);else memset(bssid,0,6);
    }
    ~ItlListenerContextTransport(){if(bss)ieee80211_release_node(&h->com.sc_ic,bss);}
    ItlListenerContextTransport(const ItlListenerContextTransport &)=delete;
    ItlListenerContextTransport &operator=(const ItlListenerContextTransport &)=delete;
    bool inGate(){return h->getMainWorkLoop()->inGate();}
    uint32_t generation(){return uint32_t(h->com.sc_generation);}
    uint64_t dmaEpoch(){return h->dmaEpoch;}
    const ItlP2p::ResourceLedger &ledger(){return h->awdlCoexistResources.view();}
    uint32_t stationReasons(bool *pendingMac=nullptr) {
        const ItlIbssExclusiveTransport health{h};uint32_t reasons=0;
        if(!h->getController() || h->getController()->isInactive())reasons|=1;
        if(!inGate())reasons|=2;
        if(!endpoint.current())reasons|=512;
        if(!health.administrativelyUp())reasons|=4;
        if(unassociated){
            if(!health.unassociatedStation())reasons|=8;
            if(h->com.sc_flags&(IWM_FLAG_HW_ERR|IWM_FLAG_RFKILL|IWM_FLAG_SHUTDOWN))reasons|=32;
            if(h->com.sc_flags&(IWM_FLAG_SCANNING|IWM_FLAG_BGSCAN|IWM_FLAG_TE_ACTIVE))reasons|=64;
            return reasons;
        }
        if(!health.associatedAndAuthorized())reasons|=8;
        if(h->com.sc_ic.ic_bss!=bss || !bss || (bss && memcmp(bss->ni_bssid,bssid,6)))reasons|=16;
        if(h->com.sc_flags&(IWM_FLAG_HW_ERR|IWM_FLAG_RFKILL|IWM_FLAG_SHUTDOWN))reasons|=32;
        if(h->com.sc_flags&(IWM_FLAG_SCANNING|IWM_FLAG_BGSCAN|IWM_FLAG_TE_ACTIVE))reasons|=64;
        auto n=reinterpret_cast<iwm_node*>(h->com.sc_ic.ic_bss);
        if(!n || n->in_phyctxt!=phy || IWM_FW_CMD_ID_AND_COLOR(n->in_id,n->in_color)!=stationMac)reasons|=128;
        const auto f=ledger().get(ItlP2p::ResourceKind::Mac,stationMac&255);
        if(pendingMac)*pendingMac=f && f->pending && !f->quarantined &&
            f->command.context==stationMac && f->command.role==IWM_FW_MAC_TYPE_BSS_STA;
        if(!f || !ItlP2p::knownMacFact(*f) || f->presence!=ItlP2p::Presence::Present ||
           f->command.context!=stationMac || f->command.role!=IWM_FW_MAC_TYPE_BSS_STA)reasons|=256;
        return reasons;
    }
    bool stationCurrent(){return stationReasons()==0;}
    bool nativeStationCurrent(uint64_t end){
        bool pending=false;
        auto reasons=stationReasons(&pending);
        while(((pending && (reasons==256 || reasons==(256|64))) || reasons==64) && itlAwdlRocNowNs()+2000000ULL<end){
            uint64_t deadline;clock_interval_to_deadline(1,kMillisecondScale,&deadline);
            if(reasons&64)h->awdlSharedNative.homeBeacon.sinceNs=0;
            if((reasons&64) && (!h->awdlSharedNativeCurrent(true) || __atomic_load_n(&h->awdlHostSearchStopPending,__ATOMIC_SEQ_CST)))return false;
            auto result=h->getMainCommandGate()->commandSleep(&h->awdlListenerContextTrace.control,deadline,THREAD_UNINT);
            if((result!=THREAD_TIMED_OUT && result!=THREAD_AWAKENED) || !h->awdlSharedNativeCurrent(true))return false;
            reasons=stationReasons(&pending);
        }
        return reasons==0;
    }
    bool permissionInvalidated() const {
        using D=ItlIbss::ExperimentObservation;
        const auto &q=h->awdlListenerContextTrace.permission;
        return h->awdlProbeCounters && q.attempted && !q.thread &&
            q.chubBefore!=h->awdlProbeCounters->ibss.get(D::MccChubCount);
    }
    bool refreshPermission(bool shared=false){
        using D=ItlIbss::ExperimentObservation;auto &q=h->awdlListenerContextTrace.permission;
        if(!stationCurrent() || !h->awdlProbeCounters || h->dmaDetaching || h->awdlIbssExclusive.ownsRadio ||
           (shared ? (!h->awdlSharedNativeCurrent() || itlSharedManagementTx ||
                h->awdlListenerContextTrace.residency.blocked() || !queueIdle()) :
                h->awdlSharedMacResources.protectedResources()) ||
           (!isset(h->com.sc_ucode_api,IWM_UCODE_TLV_API_WIFI_MCC_UPDATE) &&
            !isset(h->com.sc_enabled_capa,IWM_UCODE_TLV_CAPA_LAR_MULTI_MCC)))return false;
        const auto chub=h->awdlProbeCounters->ibss.get(D::MccChubCount);
        if(!q.arm(reinterpret_cast<uintptr_t>(current_thread()),generation(),dmaEpoch(),
            isset(h->com.sc_enabled_capa,IWM_UCODE_TLV_CAPA_LAR_SUPPORT_V3),itlAwdlRocNowNs(),chub))return false;
        const bool busy=h->awdlListenerContextTrace.state.busy;
        h->awdlListenerContextTrace.state.busy=true;
        const int error=h->iwm_send_update_mcc_cmd(&h->com,"ZZ"); // Capability-gated native GET_CURRENT only.
        h->awdlListenerContextTrace.state.busy=busy;
        const auto counters=h->awdlProbeCounters;
        return q.finish(error,generation(),dmaEpoch(),itlAwdlRocNowNs(),counters?counters->ibss.get(D::MccChubCount):UINT64_MAX,
            counters && counters->ibss.get(D::MccDecoded)) && (stationCurrent() ||
                (shared && stationReasons()==64 && h->awdlSharedNativeCurrent(true)));
    }
    bool reserve(ItlP2p::SharedMacResources::Ticket &out) {
        auto &trace=h->awdlListenerContextTrace;trace.admissionReasons=stationReasons();
        if((!unassociated && !phy) || h->awdlNativeSearchReserved())trace.admissionReasons|=512;
        if(!isset(h->com.sc_enabled_capa,IWM_UCODE_TLV_CAPA_DYNAMIC_QUOTA))trace.admissionReasons|=1024;
        if(trace.admissionReasons)return false;
        if(action<5){const bool ready=h->awdlSharedReserveMac(phy->id,1,1,out,IWM_FW_MAC_TYPE_LISTENER);
            if(!ready)trace.admissionReasons|=16384;return ready;}
        if(!h->awdlProbeEnabled || h->dmaDetaching || h->awdlIbssExclusive.ownsRadio ||
           !h->awdlCoexistResources.initialInventoryReady() || (!unassociated && phy->id==1) ||
           isset(h->com.sc_enabled_capa,IWM_UCODE_TLV_CAPA_BINDING_CDB_SUPPORT) ||
           isset(h->com.sc_enabled_capa,IWM_UCODE_TLV_CAPA_CDB_SUPPORT))trace.admissionReasons|=2048;
        const auto &own=h->com.sc_phyctxt[1];const auto f=ledger().get(ItlP2p::ResourceKind::Phy,1);
        trace.phyBytes=f?f->command.phyBytes:0;
        trace.ultraHb=isset(h->com.sc_enabled_capa,IWM_UCODE_TLV_CAPA_ULTRA_HB_CHANNELS);
        if(trace.phyBytes!=(trace.ultraHb?sizeof(iwm_phy_context_cmd_uhb):sizeof(iwm_phy_context_cmd)))trace.admissionReasons|=2048;
        if(own.id!=1 || own.ref || !f || f->command.context!=IWM_FW_CMD_ID_AND_COLOR(own.id,own.color))trace.admissionReasons|=4096;
        const auto target=&h->com.sc_ic.ic_channels[targetChannel];
        if(!target->ic_freq || (targetChannel<=14?!IEEE80211_IS_CHAN_2GHZ(target):!IEEE80211_IS_CHAN_5GHZ(target)) ||
           ieee80211_chan2ieee(&h->com.sc_ic,target)!=targetChannel)trace.admissionReasons|=8192;
        if((action==7 || action==8 || action==9 || (action==10 || action==11)) && (!isset(h->com.sc_enabled_capa,IWM_UCODE_TLV_CAPA_DQA_SUPPORT) ||
            !h->awdlListenerStation.pristine(generation(),dmaEpoch()) || !queueIdle()))trace.admissionReasons|=32768;
        if(trace.admissionReasons)return false;
        out=unassociated?h->awdlSharedMacResources.reserveUnassociatedListener(ledger(),generation(),dmaEpoch(),action==11?6:2):
            h->awdlSharedMacResources.reserveSeparate(ledger(),generation(),dmaEpoch(),phy->id,1,1,1,1,action==11?6:2);
        if(!out.valid())trace.admissionReasons|=16384;
        if(action>=9 && !activeTransmitAllowed())trace.admissionReasons|=65536;
        if(trace.admissionReasons && out.valid()){h->awdlSharedMacResources.cancelUnused(out);out={};}
        return out.valid();
    }
    bool listenerHt40(unsigned primary,bool wide)const{
        const auto first=ItlAwdl::wide80First(primary);
        if(!wide || !first || primary>IEEE80211_CHAN_MAX)return false;
        const auto &ic=h->com.sc_ic;
        const auto extension=((primary-first)/4)%2?IEEE80211_CHAN_HT40D:IEEE80211_CHAN_HT40U;
        return (ic.ic_htcaps&IEEE80211_HTCAP_CBW20_40) && (ic.ic_channels[primary].ic_flags&extension);
    }
    ItlAwdl::ListenerRxCaps listenerRxCaps(unsigned channel,bool wide){
        ItlAwdl::ListenerRxCaps caps;
        const auto &t=h->awdlListenerContextTrace.state.ticket;
        const auto &ic=h->com.sc_ic;
        if(!listenerHt40(channel,wide) || !(ic.ic_modecaps&(1<<IEEE80211_MODE_11AC)) ||
           !(ic.ic_channels[channel].ic_flags&IEEE80211_CHAN_VHT80) || !t.separate || t.role!=6)return caps;
        const auto phy=ledger().get(ItlP2p::ResourceKind::Phy,t.phy&255);
        if(!phy || phy->command.context!=t.phy || phy->command.channel!=channel)return caps;
        const auto &c=phy->command;
        const bool uhb=c.phyBytes==sizeof(iwm_phy_context_cmd_uhb);
        if(!uhb && c.phyBytes!=sizeof(iwm_phy_context_cmd))return caps;
        const unsigned width=uhb?(c.phyWire[5]>>8)&255:(c.phyWire[4]>>16)&255;
        const auto chain=c.phyWire[uhb?7:6];
        const unsigned antennas=(chain>>1)&7u;
        if(width!=ItlAwdl::iwmWidth80 || !antennas || !((chain>>12)&3))return caps;
        const bool two=ic.ic_sup_mcs[1]==0xff && (antennas&(antennas-1)) && !(chain&0x43f1u) && ((chain>>12)&3)>=2;
        caps.rxMap=le16toh(ic.ic_vht_rx_mcs_map)|(two?0xfff0:0xfffc);
        const bool dualTx=two && (h->iwm_fw_valid_tx_ant(&h->com)&3)==3;
        caps.txMap=le16toh(ic.ic_vht_tx_mcs_map)|(dualTx?0xfff0:0xfffc);
        caps.ampdu=ic.ic_ampdu_params&31;
        const unsigned exponent=(ic.ic_vhtcaps>>23)&7;
        caps.vht=(ic.ic_vhtcaps&(IEEE80211_VHTCAP_RXLDPC|IEEE80211_VHTCAP_SHORT_GI_80))|
            ((exponent>3?3:exponent)<<23); // limit to a 64 KiB aggregate
        return caps;
    }
    bool activeTransmitAllowed(){return (!initialWide || ItlSharedManagementTx::wideAllowed(h,targetChannel)) && ItlSharedManagementTx::transmitAllowed(h,targetChannel,probe149,native149);}
    ItlP2p::SharedReply phyCommand(const ItlP2p::ResourceCommand &original,bool restore,unsigned channel,bool wide=false) {
        uint8_t wire[sizeof(iwm_phy_context_cmd_uhb)]={};
        static_assert(ItlAwdl::iwmWidth80==IWM_PHY_VHT_CHANNEL_MODE80,"IWM PHY width ABI");
        const auto ticket=h->awdlListenerContextTrace.state.ticket;
        const bool dual=wide && !restore && ticket.role==6 && h->com.sc_ic.ic_sup_mcs[1]==0xff;
        const auto bytes=ItlP2p::listenerPhyWire(wire,original,channel,restore,wide,dual);
        if(!bytes)return ItlP2p::SharedReply::NotSubmitted;
        const auto reply=send(IWM_PHY_CONTEXT_CMD,wire,bytes);
        if(!dual || reply!=ItlP2p::SharedReply::NotSubmitted ||
           !h->awdlSharedMacResources.current(ticket,ledger(),generation(),dmaEpoch()))return reply;
        const unsigned rx=bytes==sizeof(iwm_phy_context_cmd_uhb)?7:6;
        if(ItlAwdl::wideRxChains(original.phyWire[rx])==original.phyWire[rx])return reply;
        // A definite refusal can retry C170's 80 MHz chain image on the same lease.
        ItlP2p::listenerPhyWire(wire,original,channel,false,true,false);
        return send(IWM_PHY_CONTEXT_CMD,wire,bytes);
    }
    ItlP2p::SharedReply preparePhy() {
        const auto &ticket=h->awdlListenerContextTrace.state.ticket;
        if(!ticket.separate)return ItlP2p::SharedReply::Accepted;
        const auto original=h->awdlSharedMacResources.originalPhy(ticket);
        if(!original)return ItlP2p::SharedReply::Unknown;
        if(!initialWide)return phyCommand(*original,false,targetChannel);
        using ItlP2p::SharedReply;
        const auto gen=generation();
        const bool allowed=ItlSharedManagementTx::wideAllowed(h,targetChannel);
        auto result=allowed?phyCommand(*original,false,targetChannel,true):SharedReply::NotSubmitted;
        if(gen!=generation())return SharedReply::Unknown;
        if(result==SharedReply::Accepted)return result;
        if(allowed)h->awdlWidePhyFailedGeneration=gen;
        if(result!=SharedReply::NotSubmitted || !stationCurrent() || !ItlSharedManagementTx::transmitAllowed(h,6))return result;
        initialWide=native149=false;targetChannel=6;
        return phyCommand(*original,false,6);
    }
    ItlP2p::SharedReply retunePhy(unsigned channel,bool wide=false) {
        if(wide && !ItlSharedManagementTx::wideAllowed(h,channel))return ItlP2p::SharedReply::NotSubmitted;
        const auto original=h->awdlSharedMacResources.originalPhy(h->awdlListenerContextTrace.state.ticket);
        if(!original)return ItlP2p::SharedReply::Unknown;
        const auto gen=generation();
        const auto result=phyCommand(*original,false,channel,wide);
        if(wide && channel==149 && result!=ItlP2p::SharedReply::Accepted && gen==generation())
            h->awdlWidePhyFailedGeneration=gen;
        return result;
    }
    ItlP2p::SharedReply restorePhy(const ItlP2p::SharedMacResources::Ticket &ticket) {
        if(h->awdlSharedMacResources.originalPhyRestored(ticket))return ItlP2p::SharedReply::Accepted;
        const auto original=h->awdlSharedMacResources.originalPhy(ticket);
        return original?phyCommand(*original,true,targetChannel):ItlP2p::SharedReply::Unknown;
    }
    bool address(uint8_t out[6]) {
        if(!stationCurrent())return false;
        if(endpoint.required){memcpy(out,endpoint.local,6);return memcmp(out,bssid,6)!=0 && memcmp(out,h->com.sc_ic.ic_myaddr,6)!=0;}
        memcpy(out,h->com.sc_ic.ic_myaddr,6);out[0]=(out[0]|2)&0xfe;out[5]^=0x5a;
        return memcmp(out,h->com.sc_ic.ic_myaddr,6)!=0 && memcmp(out,bssid,6)!=0;
    }
    void configureMac(iwm_mac_ctx_cmd &cmd) {
        if(!ItlP2p::listenerManagementMode(action))return;
        const uint8_t awdlBssid[6]={0,0x25,0,0xff,0x94,0x73};memcpy(cmd.bssid_addr,awdlBssid,6);
        if(action==11){
            if(ItlP2p::listenerWildcardBssid(6,h->awdlListenerContextTrace.action))memset(cmd.bssid_addr,0xff,6);
            cmd.p2p_dev.is_disc_extended=0;
        }
        cmd.filter_flags=htole32(ItlP2p::listenerRxFilter(le32toh(cmd.mac_type),h->awdlListenerContextTrace.action));
        if(action>=9)ItlP2p::listenerTxProfile(cmd,twoGhz());
    }
    bool observe() {
        if(action==7 || action==8 || action==9 || (action==10 || action==11))return stationTrial();
        if(action<3 || action==5)return true;
        auto &o=h->awdlListenerRx;o.startedNs=itlAwdlRocNowNs();o.sampling=true;
        const uint64_t end=o.startedNs+5000000000ULL;bool ok=true;
        while(itlAwdlRocNowNs()<end) {
            if(!stationCurrent() || !h->awdlSharedMacResources.current(h->awdlListenerContextTrace.state.ticket,
                ledger(),generation(),dmaEpoch())){o.stopReason=1;ok=false;break;}
            uint64_t deadline;clock_interval_to_deadline(100,kMillisecondScale,&deadline);
            const auto result=h->getMainCommandGate()->commandSleep(&o,deadline,THREAD_UNINT);
            if(result!=THREAD_TIMED_OUT && result!=THREAD_AWAKENED){o.stopReason=2;ok=false;break;}
        }
        o.sampling=false;o.endedNs=itlAwdlRocNowNs();return ok && stationCurrent();
    }
    bool twoGhz(){return action>=9?targetChannel<=14:action<5 && phy && phy->channel && IEEE80211_IS_CHAN_2GHZ(phy->channel);}
    bool closeAdmission(const ItlP2p::SharedMacResources::Ticket &t) {
        if(!h->awdlSharedMacResources.owns(t))return false;
        h->awdlListenerContextTrace.state.admissionClosed=true;return true;
    }
    bool noDataResources(const ItlP2p::SharedMacResources::Ticket &) {
        // Station/queue/DMA retirement must finish before removing their MAC/PHY.
        return h->awdlListenerContextTrace.state.admissionClosed &&
            !h->awdlListenerContextTrace.residency.blocked() &&
            !h->awdlListenerStation.blocks(h->awdlListenerContextTrace.state.ticket) &&
            (!h->awdlSharedNative.active || (h->awdlSharedNative.stopping && !ItlSharedNativeControlBusy(h->getController())));
    }
    void queueSnapshot(uint32_t out[6]) {
        auto &sc=h->com;const auto &q=sc.txq[2];out[0]=q.queued;out[1]=q.cur;out[2]=q.read;out[3]=q.tail;
        out[4]=0;out[5]=q.desc && q.cmd && sc.sched_dma.vaddr;
        for(unsigned i=0;i<IWM_TX_RING_COUNT;++i)if(q.data[i].m || q.data[i].in || q.data[i].commandPending)++out[4];
    }
    bool queueIdle() {
        uint32_t out[6];queueSnapshot(out);return out[5] && !out[0] && out[1]<IWM_TX_RING_COUNT && out[1]==out[3] && !out[4];
    }
    ItlP2p::SharedReply peerBaCommand(unsigned tid,const ItlAwdl::RxBaRequest *request,uint32_t *status=nullptr){
        const auto &n=h->awdlSharedNative;
        iwm_add_sta_cmd cmd={};cmd.sta_id=IWM_AWDL_PEER_STA;cmd.mac_id_n_color=htole32(n.ticket.mac);
        cmd.add_modify=IWM_STA_MODE_MODIFY;
        if(request){
            cmd.modify_mask=IWM_STA_MODIFY_ADD_BA_TID;cmd.add_immediate_ba_tid=tid;
            cmd.add_immediate_ba_ssn=htole16(request->ssn);cmd.rx_ba_window=htole16(request->window);
        }else{cmd.modify_mask=IWM_STA_MODIFY_REMOVE_BA_TID;cmd.remove_immediate_ba_tid=tid;}
        const bool typed=isset(h->com.sc_ucode_api,IWM_UCODE_TLV_API_STA_TYPE);
        return send(IWM_ADD_STA,&cmd,typed?sizeof(cmd):sizeof(iwm_add_sta_cmd_v7),status);
    }
    bool setPeerBaFilter(bool narrow){
        auto &trace=h->awdlListenerContextTrace;auto &lane=trace.peerLane;auto &f=lane.filter;
        const auto &t=trace.state.ticket;const uint64_t owner=lane.serial;
        if(!owner || owner!=t.serial || f.changing || !queueIdle() || trace.residency.blocked())return false;
        if(!f.saved){
            if(!narrow)return true;
            const auto c=trace.currentMacImage(t);
            if(!c || trace.action!=14 || le32toh(c->filter_flags)!=ItlP2p::listenerRxFilter(t.role,14) ||
               memcmp(c->node_addr,h->awdlSharedNative.local,6))return false;
            f.discovery=*c;f.saved=true;
        }
        f.changing=true;f.target=narrow;
        const auto cmd=f.image(narrow);
        const auto result=send(IWM_MAC_CONTEXT_CMD,&cmd,sizeof(cmd));
        if(lane.serial!=owner)return false;
        f.changing=false;
        if(result!=ItlP2p::SharedReply::Accepted)return false;
        f.narrow=narrow;f.saved=narrow;++f.changes;return true;
    }
    bool servicePeerTxBa(uint64_t now,unsigned selected=0){
        using Ba=ItlAwdl::PeerTxBa;
        using Reply=ItlP2p::SharedReply;
        auto &n=h->awdlSharedNative;auto &trace=h->awdlListenerContextTrace;
        auto &lane=trace.peerLane;auto &ba=lane.txBa;auto &ring=h->com.txq[IWM_AWDL_AGG_QUEUE];
        const auto owner=lane.serial;
        const auto &flow=n.transferFlows[n.transferFlowIndex];
        if(ba.phase==Ba::Ready && now>=ba.lastUse && !ba.ready(now)){
            ba.phase=Ba::NeedDisable;
            lane.recordBaEvent(lane.TxTimeout,0,ba.timeoutTu,nullptr,uint32_t(now/1000000));
        }
        if(!ring.desc || !ring.cmd || ring.queued || ring.cur!=ring.tail ||
           (ba.queueEnabled && (ba.next&255)!=ring.cur) ||
           !n.flowCurrent(flow,now) || memcmp(flow.peer,lane.address,6) ||
           (!flow.quic && (flow.tcpInbound || (flow.ports&65535)!=8770)) || flow.uploadAckBytes<n.BulkTransferBytes ||
           n.transferRate.htDisabled || n.transferRate.unsupported ||
           !n.transferHt.fresh(n.ticket.generation,now) || !n.transferHt.mcs ||
           ba.commandPending() || ba.phase==Ba::Closed)return false;
        if(ba.phase==Ba::Ready){
            // A TCP sender can run out of credit just short of advancing the
            // remote reorder window. Use an existing visit, never force a retune.
            constexpr uint64_t grace=4ULL*ItlAwdl::NativeSyncProfile::periodUs*1000;
            if(flow.quic || !n.wide80 || n.radioChannel!=149 ||
               !ba.gapStalled(now,flow.ports,flow.homeUploadReturnNs,flow.ackedTcpTail-flow.peerTcpAck,grace) ||
               !peerBaVisit(lane.address))return false;
            const auto dialog=ba.token;
            const auto distance=(ba.next-ba.gapNext)&4095;
            uint8_t close[30];ItlAwdl::PeerRxBaWindow::buildDelba(close,lane.address,n.local,0);
            close[27]=8; // Initiator bit, not a receive-side teardown.
            ba.closingGap=true;
            const bool ok=managementTrial(close,sizeof(close));releaseControl();
            if(lane.serial!=owner || ba.token!=dialog)return true;
            ba.closingGap=false;
            if(trace.management.submittedNs && ba.phase==Ba::Ready){
                // Even a lost response may mean the peer has closed its BA.
                const bool ack=ok && (trace.management.status&IWM_TX_STATUS_MSK)==IWM_TX_STATUS_SUCCESS;
                lane.recordBaEvent(ack?lane.TxGapClose:lane.TxGapUnconfirmed,0,distance,nullptr,uint32_t(itlAwdlRocNowNs()/1000000));
                ba.phase=Ba::NeedDisable;
            }
            return trace.management.submittedNs!=0;
        }
        const bool disabling=ba.phase==Ba::NeedDisable;
        // A pair is evidence for opening a dialog. Once the peer accepts,
        // unrelated queue heads must not postpone installing that agreement.
        if(!disabling && ba.phase!=Ba::Agreed && !n.queuedUploadPair(h->awdlNativeDiscovery,now,false,false,selected))return false;
        if(disabling || ba.phase==Ba::Agreed){
            const bool renewal=ba.queueEnabled;
            const auto dialog=ba.token;
            const auto pending=disabling?Ba::Disabling:Ba::Configuring;
            ba.phase=pending;
            if(!renewal && !disabling){
                iwm_lq_cmd lq={};lq.sta_id=IWM_AWDL_PEER_STA;
                const auto valid=h->iwm_fw_valid_tx_ant(&h->com);
                lq.single_stream_ant_msk=valid&-valid;
                const auto mask=n.transferHt.mcs & h->com.sc_ic.ic_sup_mcs[0];
                if(!mask || !lq.single_stream_ant_msk){ba.phase=Ba::Closed;return true;}
                const auto rate=n.transferRate.request(n.radioChannel,uint8_t(mask));
                if(!ItlAwdl::listenerSisoHt(rate)){ba.phase=Ba::Closed;return true;}
                // The firmware API has separate antenna masks even for a SISO retry table.
                lq.dual_stream_ant_msk=(valid & 3)==3?3:0;
                ba.rate=rate;
                const unsigned antenna=unsigned(lq.single_stream_ant_msk)<<14;
                const auto caps=listenerRxCaps(n.radioChannel,n.wide80);
                ba.wideTableMax=0;
                if(lane.wideTxStation && lq.dual_stream_ant_msk==3 && caps.enabled() && n.transferHt.receivesVhtTwo()){
                    const auto local=ItlAwdl::listenerVhtTwoMax(caps.txMap);
                    const auto peer=ItlAwdl::listenerVhtTwoMax(n.transferHt.vhtRxMap);
                    ba.wideTableMax=local<peer?local:peer;
                }
                ba.wideTableChannel=ba.wideTableMax?n.radioChannel:0;
                // The descriptor selects a starting MCS without interrupting the BA agreement.
                for(unsigned mcs=ba.wideTableMax;mcs>=ItlAwdl::listenerVhtFloor;--mcs)
                    lq.rs_table[lq.mimo_delim++]=htole32(ItlAwdl::listenerVht80TwoBase|(3u<<14)|mcs);
                for(unsigned i=lq.mimo_delim;i<nitems(lq.rs_table);++i)
                    lq.rs_table[i]=htole32(antenna|(i<unsigned(lq.mimo_delim)+2?rate:13u));
                lq.agg_time_limit=htole16(ItlIbss::kListenerBulkLifetimeUs);
                // The queue survives BA renewal. Host supply follows each new peer window.
                lq.agg_disable_start_th=3;
                lq.agg_frame_cnt_limit=ba.window && ba.window<63?ba.window:63;
                const auto quality=send(IWM_LQ_CMD,&lq,sizeof(lq));
                if(lane.serial!=owner || ba.token!=dialog)return true;
                if(quality!=Reply::Accepted || ba.phase!=Ba::Configuring){ba.phase=Ba::Closed;++lane.txBaErrors;return true;}
                iwm_scd_txq_cfg_cmd q={};q.sta_id=IWM_AWDL_PEER_STA;q.scd_queue=IWM_AWDL_AGG_QUEUE;
                q.enable=1;q.aggregate=1;q.ssn=htole16(ba.next);q.window=IWM_FRAME_LIMIT;q.tx_fifo=IWM_TX_FIFO_BE;
                const auto queue=send(IWM_SCD_QUEUE_CFG,&q,sizeof(q));
                if(lane.serial!=owner || ba.token!=dialog)return true;
                ba.queueEnabled=queue!=Reply::NotSubmitted;
                if(queue!=Reply::Accepted || ba.phase!=Ba::Configuring){ba.phase=Ba::Closed;++lane.txBaErrors;return true;}
            }
            // API46 stops the old TX TID after outstanding descriptors drain, then enables
            // it on the new peer agreement. Queue 19 keeps its SSN throughout renewal.
            iwm_add_sta_cmd sta={};
            sta.sta_id=IWM_AWDL_PEER_STA;sta.mac_id_n_color=htole32(n.ticket.mac);
            sta.add_modify=IWM_STA_MODE_MODIFY;sta.modify_mask=IWM_STA_MODIFY_TID_DISABLE_TX;
            sta.tid_disable_tx=htole16(disabling?0xffff:0xfffe);
            if(!renewal && !disabling){
                sta.modify_mask|=IWM_STA_MODIFY_QUEUES;
                sta.tfd_queue_msk=htole32((1u<<IWM_AWDL_PEER_QUEUE)|(1u<<IWM_AWDL_AGG_QUEUE));
            }
            const auto result=send(IWM_ADD_STA,&sta,isset(h->com.sc_ucode_api,IWM_UCODE_TLV_API_STA_TYPE)?sizeof(sta):sizeof(iwm_add_sta_cmd_v7));
            if(lane.serial!=owner || ba.token!=dialog)return true;
            if(result!=Reply::Accepted || ba.phase!=pending){ba.phase=Ba::Closed;++lane.txBaErrors;return true;}
            if(disabling){
                ba.awaitingRenewedBatch=false;ba.phase=Ba::Idle;
                lane.recordBaEvent(lane.TxTidDisabled,0,ba.next,nullptr,uint32_t(itlAwdlRocNowNs()/1000000));
                return true;
            }
            ba.lastUse=itlAwdlRocNowNs();ba.phase=Ba::Ready;++lane.txBaAgreements;
            ba.awaitingRenewedBatch=renewal;
            if(renewal)lane.recordBaEvent(lane.TxRenewed,0,ba.next,nullptr,uint32_t(ba.lastUse/1000000));
            return true;
        }
        // Keep a timed-out dialog available for its late response; only a fresh eligible visit opens a new one.
        if(!ba.requestDue(now,n.RetargetIntervalNs))return false;
        if(!trace.residency.eventSubmissionCurrent(trace.residency.uid(),2) || !h->iwm_nic_lock(&h->com))return false;
        const auto gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
        if(!trace.residency.mayTransmit(n.ticket,gp2,false) ||
           n.uploadBaVisitDelay(h->awdlNativeDiscovery,lane.address,gp2,now)!=0)return false;
        uint8_t request[33];ba.request(request,lane.address,n.local,ring.cur,now);
        managementTrial(request,sizeof(request));releaseControl();
        if(lane.serial==owner){
            if(trace.management.submittedNs)++lane.txBaRequests;
            else if(ba.phase==Ba::Waiting && ba.attempts)--ba.attempts;
        }
        return true;
    }
    bool peerBaVisit(const uint8_t *peer,bool answer=false){
        auto &event=h->awdlListenerContextTrace.residency;
        if(!event.eventSubmissionCurrent(event.uid(),2) || !h->iwm_nic_lock(&h->com))return false;
        const auto gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
        auto &n=h->awdlSharedNative;
        return event.mayTransmit(n.ticket,gp2,false) &&
            n.dataVisitDelay(peer,gp2,itlAwdlRocNowNs(),0,nullptr,nullptr,false,nullptr,answer)==0;
    }
    uint32_t peerBaAnswerDelay(uint32_t gp2,uint64_t now,uint32_t horizon){
        const auto &n=h->awdlSharedNative;
        const auto &lane=h->awdlListenerContextTrace.peerLane;
        if(!lane.matches(n.ticket.serial,lane.address) || lane.disabledSerial==lane.serial ||
           !lane.filter.narrow || !n.peerReady(h->awdlNativeDiscovery,lane.address))
            return n.NoVisit;
        for(unsigned tid=0;tid<8;++tid){
            if(lane.rxAnswerPending(tid,n.modelEpoch))
                return n.dataVisitDelay(lane.address,gp2,now,horizon,nullptr,nullptr,false,nullptr,true);
        }
        return n.NoVisit;
    }
    // TCP discovery retries every five seconds. QUIC can keep the same tuple
    // across a longer probe timeout; only fresh peer traffic renews its proof.
    uint64_t handshakeReplyAt(const uint8_t *peer,uint64_t now)const{
        const auto &d=h->awdlNativeDiscovery;
        const int index=d.peerIndex(peer);
        const auto synAck=index>=0?d.peers[index].synAckAt:0;
        uint64_t reply=d.incomingOpen(peer,now);
        if(synAck>reply && now>=synAck && now-synAck<5000000000ULL)reply=synAck;
        const auto &n=h->awdlSharedNative;
        for(const auto &flow:n.transferFlows){
            const auto at=flow.quicReplyNs;
            if(flow.quic && at>reply && now>=at && now-at<n.RetargetIntervalNs &&
               !memcmp(peer,flow.peer,6))reply=at;
        }
        return reply;
    }
    bool receivingHandshake(const uint8_t *peer,uint64_t now)const{
        const auto &n=h->awdlSharedNative;
        for(const auto &flow:n.transferFlows)
            if(flow.tcpInbound && (flow.ports&65535)==8770 && !memcmp(flow.peer,peer,6) &&
               n.flowCurrent(flow,now))return true;
        return false;
    }
    // Prefer a real direction reversal over an unrelated discovery retry.
    bool returningSender(const uint8_t *peer,uint64_t now)const{
        const auto &n=h->awdlSharedNative;
        return n.transferAtNs && now>=n.transferAtNs && now-n.transferAtNs<600000000000ULL &&
            !memcmp(n.transferPeer,peer,6) && h->awdlNativeDiscovery.recentBaAgreement(peer,now);
    }
    bool idleTransferOwner(uint64_t now)const{
        const auto &n=h->awdlSharedNative;
        return !n.bulkWindowPeer(n.transferPeer,now) &&
               !n.transferPeerQueued(h->awdlNativeDiscovery,now,true);
    }
    const uint8_t *incomingLaneTarget(uint64_t now){
        const auto &d=h->awdlNativeDiscovery;
        const auto &lane=h->awdlListenerContextTrace.peerLane;
        // Once committed to a new inbound handshake, finish its installed
        // answer even if the previous peer queues a late feedback packet.
        // This exception never allocates a station or selects a foreign TID.
        if(d.incomingOpen(lane.address,now) && lane.matches(h->awdlSharedNative.ticket.serial,lane.address)){
            for(unsigned tid=0;tid<8;++tid)
                if(lane.rxAnswerPending(tid,h->awdlSharedNative.modelEpoch))return lane.address;
        }
        if(!idleTransferOwner(now))return nullptr;
        if(lane.rxWork() && d.incomingOpen(lane.address,now))return lane.address;
        const auto *next=earlyLaneTarget(now);
        return next && d.incomingOpen(next,now)?next:nullptr;
    }
    bool servicePeerBa(uint64_t now,int uploadAt=-1){
        using Reply=ItlP2p::SharedReply;
        auto &n=h->awdlSharedNative;auto &trace=h->awdlListenerContextTrace;auto &lane=trace.peerLane;
        const auto owner=lane.serial;
        if(lane.disabledSerial==owner || !lane.matches(n.ticket.serial,lane.address) ||
           (n.transferRecent(now) && memcmp(n.transferPeer,lane.address,6) &&
            incomingLaneTarget(now)!=lane.address) || !n.peerReady(h->awdlNativeDiscovery,lane.address) ||
           itlSharedManagementTx || !h->awdlSharedNativeRoleReady() || !stationCurrent())return false;
        if(uploadAt>=0)return n.transferRecent(now) && servicePeerTxBa(now,unsigned(uploadAt));
        const auto &discovery=h->awdlNativeDiscovery;
        const auto *yieldForOpen=n.transferRecent(now) ? nullptr : discovery.otherPeerAwaitingSynAck(lane.address,now);
        const bool opening=!n.transferRecent(now) && (receivingHandshake(lane.address,now) || handshakeReplyAt(lane.address,now));
        const auto *next=incomingLaneTarget(now);
        if(!next && !n.transferRecent(now) && !opening)next=earlyLaneTarget(now);
        bool handoff=next && memcmp(next,lane.address,6) &&
            (returningSender(next,now) || discovery.incomingOpen(next,now) || receivingHandshake(next,now));
        if(opening){
            if(yieldForOpen)lane.recordBaEvent(lane.KeepHandshake,0,yieldForOpen->synPort,yieldForOpen->key.mac,uint32_t(now/1000000));
            yieldForOpen=nullptr;
        }
        // An outbound discovery SYN-ACK is cached for five seconds,
        // but an ADDBA from the next device lives only two. Once the
        // old dialog is quiet, let a newer, matched reply + request
        // finish negotiation before the sender abandons aggregation.
        if(opening && !handoff && !receivingHandshake(lane.address,now) &&
           !discovery.incomingOpen(lane.address,now) && idleTransferOwner(now)){
            const auto *candidate=earlyLaneTarget(now);
            const auto reply=candidate?handshakeReplyAt(candidate,now):0;
            if(reply && reply>handshakeReplyAt(lane.address,now) &&
               memcmp(candidate,lane.address,6) && !discovery.otherPeerAwaitingSynAck(candidate,now,ItlAwdl::SharedNativeDiscovery::UploadFeedback::CycleNs)){
                bool quiet=true;
                for(const auto *w:lane.rxBa)
                    if(w && (!w->offered || !w->lastActivityNs || now<w->lastActivityNs ||
                       now-w->lastActivityNs<ItlAwdl::SharedNativeDiscovery::UploadFeedback::CycleNs))quiet=false;
                if(quiet){next=candidate;handoff=true;}
            }
        }
        if(handoff)for(unsigned i=0;i<8;++i)
            if(lane.requests[i].pending || (lane.rxBa[i] && lane.rxBa[i]->present))handoff=false;
        const auto confirmed=yieldForOpen?discovery.recentBaAgreement(lane.address,now):0;
        // Allow one discovery retry for the first incoming SYN after a confirmed reversal.
        if(confirmed && now-confirmed<5000000000ULL && returningSender(lane.address,now))yieldForOpen=nullptr;
        const bool returning=yieldForOpen && confirmed;
        bool needFilter=false;
        for(auto w:lane.rxBa)if(w && w->installed)needFilter=true;
        const auto &flow=n.transferFlows[n.transferFlowIndex];
        const auto rxAt=flow.lastBulkRxNs;
        const bool receivingBulk=(flow.tcpInbound || flow.quic) && !memcmp(flow.peer,lane.address,6) &&
            rxAt && now>=rxAt && now-rxAt<2*ItlAwdl::SharedNativeDiscovery::UploadFeedback::CycleNs;
        bool answeringRx=false;
        for(unsigned tid=0;tid<8;++tid)
            answeringRx|=lane.rxAnswerPending(tid,n.modelEpoch);
        // The firmware needs the station filter to send this installed dialog's
        // answer. Let the answer finish before reopening for a competing SYN.
        if(needFilter && !receivingBulk && !answeringRx && !discovery.incomingOpen(lane.address,now) &&
           (opening || n.transferRecent(now)) &&
           discovery.otherPeerAwaitingSynAck(lane.address,now,ItlAwdl::SharedNativeDiscovery::UploadFeedback::CycleNs))
            needFilter=false;
        const auto *openingPeer=needFilter && !receivingBulk ?
            n.otherPeerQuicOpening(discovery,lane.address,now):nullptr;
        const bool tcpOpening=needFilter && !receivingBulk && !openingPeer && n.reply.opening &&
            n.reply.current(now) && memcmp(n.reply.peer,lane.address,6) && n.peerReady(discovery,n.reply.peer);
        if(tcpOpening)openingPeer=n.reply.peer;
        if(openingPeer)for(unsigned tid=0;tid<8;++tid){
            const auto *window=lane.rxBa[tid];
            if(lane.requests[tid].pending || (window && (window->present ||
               now<window->lastActivityNs || now-window->lastActivityNs<2*ItlAwdl::SharedNativeDiscovery::UploadFeedback::CycleNs)))
                openingPeer=nullptr;
        }
        // An idle RX agreement can mask a different peer's first handshake flight.
        // Open for one rendezvous cycle per verified opening without deleting the agreement.
        if(openingPeer)needFilter=false;
        if(needFilter!=lane.filter.narrow){
            const auto &ring=h->com.txq[IWM_AWDL_PEER_QUEUE];
            if(trace.residency.blocked() || ring.queued || ring.cur!=ring.tail || !queueIdle())return false;
            if(openingPeer)
                lane.recordBaEvent(tcpOpening?lane.TcpOpenFilter:lane.QuicOpenFilter,0,0,openingPeer,uint32_t(now/1000000));
            if(!setPeerBaFilter(needFilter) && lane.serial==owner){++lane.baErrors;lane.disabledSerial=owner;}
            return true;
        }
        for(unsigned tid=0;tid<8;++tid){
            auto &req=lane.requests[tid];auto window=lane.rxBa[tid];
            // A request received while a firmware wait released the gate can be newer than this tick.
            const int32_t ageMs=int32_t(uint32_t(now/1000000)-lane.pendingAtMs[tid]);
            // Adoption can happen near the end of the early cache lifetime.
            // A matching installed dialog with current transport activity gets
            // one more schedule to reach an eligible response window.
            constexpr auto cycleMs=ItlAwdl::SharedNativeDiscovery::UploadFeedback::CycleNs/1000000;
            const bool awaitingAnswer=lane.rxAnswerPending(tid,n.modelEpoch);
            const auto answerAgeMs=int32_t(lane.RequestAgeMs+(awaitingAnswer?cycleMs:0));
            // An installed dialog gets its bounded opportunity even before the peer sends TLS.
            const bool keepAnswer=(awaitingAnswer || (returning && (req.pending || (window && window->offered)))) &&
                ageMs>=0 && ageMs<=answerAgeMs;
            const bool yieldTid=yieldForOpen && !keepAnswer;
            if(req.pending && (yieldTid || ageMs>answerAgeMs)){
                if(yieldTid){
                    ++lane.yieldedBa;
                    lane.recordBaEvent(lane.YieldRequest,tid,yieldForOpen->synPort,yieldForOpen->key.mac,uint32_t(now/1000000));
                }else{
                    ++lane.expiredBa;
                    lane.recordBaEvent(lane.RxRequestExpired,tid,req.token,nullptr,uint32_t(now/1000000));
                }
                req.pending=false;if(window && !window->offered)req.remove=true;
            }
            if(window && window->installed && window->offered){
                // Bulk TCP can go quiet between ASK and UPLOAD while the link agreement is in use.
                const bool idle=handoff || (yieldTid && !window->present) || (!opening && !n.transferRecent(now) && now>=window->lastActivityNs &&
                    now-window->lastActivityNs>=n.RetargetIntervalNs);
                if(req.pending && window->closeTries)req.remove=true;
                if(!window->closeTries && (!idle || req.pending))window->closeStartedNs=0;
                if(!req.pending && !req.remove && (idle || window->closeTries)){
                    if(!window->closeStartedNs){
                        window->closeStartedNs=now;
                        if(handoff)lane.recordBaEvent(lane.YieldToReceiver,tid,0,next,uint32_t(now/1000000));
                        else if(yieldForOpen)lane.recordBaEvent(lane.YieldWindow,tid,yieldForOpen->synPort,yieldForOpen->key.mac,uint32_t(now/1000000));
                    }
                    if((now>=window->closeStartedNs && now-window->closeStartedNs>=3000000000ULL) || window->closeTries>=3){
                        ++lane.idleDelbaForced;req.remove=true;
                    }else if(!window->lastCloseTryNs || (now>=window->lastCloseTryNs && now-window->lastCloseTryNs>=300000000ULL)){
                        if(!peerBaVisit(lane.address))continue;
                        uint8_t frame[30];window->buildDelba(frame,lane.address,n.local,tid);
                        window->lastCloseTryNs=now;
                        const bool ok=managementTrial(frame,sizeof(frame));releaseControl();
                        if(lane.serial==owner && lane.rxBa[tid]==window && trace.management.submittedNs){
                            ++window->closeTries;
                            if(ok && (trace.management.status&IWM_TX_STATUS_MSK)==IWM_TX_STATUS_SUCCESS){
                                ++lane.idleDelbaAcked;req.remove=true;
                            }
                        }
                        return true;
                    }
                }
            }
            // A BAR or retried aggregate for an unbound TID needs a new dialog with the sender.
            if(n.transferRecent(now) && lane.needsSetupNotice(tid,now) && peerBaVisit(lane.address)){
                uint8_t frame[30];
                ItlAwdl::PeerRxBaWindow::buildDelba(frame,lane.address,n.local,tid,ItlAwdl::SetupRequired);
                lane.setupRequiredTid=uint8_t(tid);lane.missingBaAttemptNs=now;
                const bool ok=managementTrial(frame,sizeof(frame));releaseControl();
                if(lane.serial==owner){
                    lane.setupRequiredTid=8;
                    if(trace.management.submittedNs){
                        ++lane.setupRequiredSent;
                        if(ok && (trace.management.status&IWM_TX_STATUS_MSK)==IWM_TX_STATUS_SUCCESS)++lane.setupRequiredAcked;
                    }
                }
                return true;
            }
            if(!req.pending && !req.remove)continue;
            if(window && (req.remove || !window->request.same(req))){
                if(trace.residency.blocked())continue;
                const auto result=peerBaCommand(tid,nullptr);
                if(lane.serial!=owner || lane.rxBa[tid]!=window)return true;
                if(window->installed && window->present && window->modelEpoch==n.modelEpoch)
                    window->advance((window->head+window->request.window)&4095,
                        [&](const uint8_t *w,unsigned len){h->awdlSharedNativeOrdered(w,len,ItlAwdl::decodeRawRx(w,len,true),window->modelEpoch);});
                if(result!=Reply::Accepted){
                    ++lane.baErrors;req.pending=req.remove=false;window->installed=false;
                    lane.disabledSerial=owner;return true;
                }
                if(!req.remove)++lane.replacedBa;
                delete window;lane.rxBa[tid]=nullptr;req.remove=false;++lane.baRemoved;return true;
            }
            if(req.remove){req.remove=false;if(!req.pending)continue;}
            if(!window){
                if(trace.residency.blocked())continue;
                unsigned allocated=0;for(auto other:lane.rxBa)if(other)++allocated;
                if(allocated+h->com.sc_rx_ba_sessions>=IWM_MAX_RX_BA_SESSIONS ||
                   (!isset(h->com.sc_ucode_api,IWM_UCODE_TLV_API_STA_TYPE) && req.window!=64)){
                    req.pending=false;++lane.baErrors;continue;
                }
                window=new ItlAwdl::PeerRxBaWindow;
                if(!window){req.pending=false;++lane.baErrors;continue;}
                window->request=req;window->head=req.ssn;window->modelEpoch=n.modelEpoch;
                req.adding=true;
                uint32_t status=0;auto result=peerBaCommand(tid,&window->request,&status);
                if(lane.serial!=owner){delete window;return true;}
                lane.baLastFwStatus=status;
                // New dialogs and retransmitted requests can arrive while ADD_STA releases the gate.
                const bool sameRequest=req.adding;req.adding=false;
                if(result!=Reply::Accepted){
                    delete window;++lane.baErrors;if(sameRequest)req.pending=false;
                    if(result==Reply::Unknown)lane.disabledSerial=owner;
                    return true;
                }
                window->id=(status&IWM_ADD_STA_BAID_MASK)>>IWM_ADD_STA_BAID_SHIFT;
                bool usable=(status&IWM_ADD_STA_BAID_VALID_MASK) && window->id<nitems(h->com.sc_rxba_data) &&
                    h->com.sc_rxba_data[window->id].baid==IWM_RX_REORDER_DATA_INVALID_BAID;
                for(auto other:lane.rxBa)if(other && other->id==window->id)usable=false;
                lane.rxBa[tid]=window;
                if(!usable){++lane.baErrors;req.remove=true;if(sameRequest)req.pending=false;return true;}
                window->installed=true;++lane.baInstalled;return true;
            }
            if(!lane.filter.narrow || !window->installed || window->answerVisit==trace.residency.uid() || !peerBaVisit(lane.address,true))continue;
            uint8_t answer[33];window->buildAnswer(answer,lane.address,n.local,tid);
            const auto answered=req;window->answerVisit=trace.residency.uid();
            const bool ok=managementTrial(answer,sizeof(answer));
            releaseControl();
            if(lane.serial==owner && lane.rxBa[tid]==window){
                lane.baLastTxError=trace.management.error;
                if(trace.management.submittedNs){++lane.baAnswers;window->offered=true;window->lastActivityNs=itlAwdlRocNowNs();}
                if(ok && (trace.management.status&IWM_TX_STATUS_MSK)==IWM_TX_STATUS_SUCCESS){
                    lane.recordBaEvent(lane.RxConfirmed,tid,answered.token,nullptr,uint32_t(itlAwdlRocNowNs()/1000000));
                    ++lane.baAcked;if(req.same(answered))req.pending=false;
                    auto &d=h->awdlNativeDiscovery;
                    const int index=d.peerIndex(lane.address);
                    if(index>=0 && d.peers[index].key.epoch==window->modelEpoch &&
                       d.peers[index].key.generation==n.ticket.generation && !d.peers[index].retiring)
                        d.peers[index].lastBaConfirmedNs=itlAwdlRocNowNs();
                }
            }
            return true;
        }
        return n.transferRecent(now) && servicePeerTxBa(now);
    }
    bool retirePeerLane() {
        using namespace ItlP2p;
        auto &lane=h->awdlListenerContextTrace.peerLane;
        using Lane=ListenerContextTrace::PeerLane;
        if(lane.phase==Lane::Empty)return true;
        if(lane.txBa.commandPending())return false;
        const auto &ticket=h->awdlListenerContextTrace.state.ticket;
        auto &ring=h->com.txq[IWM_AWDL_PEER_QUEUE];
        const auto owner=ticket.serial;
        if(lane.serial!=owner || (lane.phase!=Lane::Ready && lane.phase!=Lane::QueueEnabled && lane.phase!=Lane::StationOnly) ||
           itlSharedManagementTx || ring.queued || ring.cur!=ring.tail)return false;
        if(lane.txBa.queueEnabled){
            const auto &agg=h->com.txq[IWM_AWDL_AGG_QUEUE];
            if(agg.queued || agg.cur!=agg.tail)return false;
            lane.txBa.phase=ItlAwdl::PeerTxBa::Closed;
            iwm_scd_txq_cfg_cmd disable={};disable.sta_id=IWM_AWDL_PEER_STA;disable.scd_queue=IWM_AWDL_AGG_QUEUE;
            if(send(IWM_SCD_QUEUE_CFG,&disable,sizeof(disable))!=SharedReply::Accepted || lane.serial!=owner)return false;
            lane.txBa.queueEnabled=false;
        }
        if(lane.phase==Lane::Ready){
            lane.phase=Lane::Configuring;
            for(unsigned tid=0;tid<8;++tid)if(lane.rxBa[tid]){
                auto *window=lane.rxBa[tid];
                const auto result=peerBaCommand(tid,nullptr);
                if(lane.serial!=owner || lane.rxBa[tid]!=window)return false;
                // REMOVE_STA below also disposes all firmware BA sessions for this station.
                if(result==SharedReply::Accepted)++lane.baRemoved;
                else ++lane.baErrors;
                // Firmware teardown does not change ownership of data already in host memory.
                if(window->installed && window->present && window->modelEpoch==h->awdlSharedNative.modelEpoch)
                    window->advance((window->head+window->request.window)&4095,
                        [&](const uint8_t *w,unsigned len){h->awdlSharedNativeOrdered(w,len,ItlAwdl::decodeRawRx(w,len,true),window->modelEpoch);});
                delete window;lane.rxBa[tid]=nullptr;
            }
            lane.phase=Lane::Ready;
            if(lane.filter.saved && !setPeerBaFilter(false))return false;
        }
        if(lane.phase!=Lane::StationOnly){
            const auto previous=lane.phase;
            iwm_scd_txq_cfg_cmd disable={};disable.sta_id=IWM_AWDL_PEER_STA;
            disable.scd_queue=IWM_AWDL_PEER_QUEUE;disable.tid=IWM_MAX_TID_COUNT;
            lane.phase=Lane::Configuring;
            auto result=send(IWM_SCD_QUEUE_CFG,&disable,sizeof(disable));
            if(lane.serial!=owner)return false;
            if(result!=SharedReply::Accepted){lane.phase=result==SharedReply::NotSubmitted?previous:Lane::Uncertain;return false;}
            lane.phase=previous==Lane::Ready?Lane::StationOnly:Lane::Empty;
        }
        if(lane.phase==Lane::StationOnly){
            iwm_rm_sta_cmd remove={};remove.sta_id=IWM_AWDL_PEER_STA;
            lane.phase=Lane::Configuring;
            auto result=send(IWM_REMOVE_STA,&remove,sizeof(remove));
            if(lane.serial!=owner)return false;
            if(result!=SharedReply::Accepted){lane.phase=result==SharedReply::NotSubmitted?Lane::StationOnly:Lane::Uncertain;return false;}
        }
        lane.clearBa();lane.phase=Lane::Empty;lane.serial=0;++lane.removals;
        return true;
    }
    const uint8_t *peerLaneTarget(uint64_t now){
        auto &n=h->awdlSharedNative;auto &lane=h->awdlListenerContextTrace.peerLane;
        // Complete the old receive agreement's teardown before moving the station.
        if(const auto *next=incomingLaneTarget(now)){
            if(lane.matches(n.ticket.serial,lane.address) && lane.rxWork())return lane.address;
            return next;
        }
        if(n.transferRecent(now))return n.transferPeer;
        if(lane.matches(n.ticket.serial,lane.address) && lane.rxWork())return lane.address;
        return earlyLaneTarget(now);
    }
    const uint8_t *earlyLaneTarget(uint64_t now){
        auto &n=h->awdlSharedNative;auto &lane=h->awdlListenerContextTrace.peerLane;
        // Before bulk classification, require both local transport evidence and the same peer's ADDBA.
        if(lane.earlySerial!=n.ticket.serial)return nullptr;
        const uint8_t *peer=nullptr;uint64_t latest=0;bool incomingSelected=false;
        for(const auto &flow:n.transferFlows){
            const bool incoming=flow.tcpInbound && (flow.ports&65535)==8770;
            if((incomingSelected && !incoming) || (incoming==incomingSelected && flow.at<=latest) ||
               !n.flowCurrent(flow,now) || (!incoming && (now-flow.at>uint64_t(lane.RequestAgeMs)*1000000 ||
               h->awdlNativeDiscovery.otherPeerAwaitingSynAck(flow.peer,now))) ||
               !lane.recentEarlyRequest(flow.peer,uint32_t(now/1000000)) || !n.peerReady(h->awdlNativeDiscovery,flow.peer))continue;
            latest=flow.at;peer=flow.peer;incomingSelected=incoming;
        }
        const uint8_t *receiver=nullptr,*opening=nullptr;uint64_t newest=0;
        // A TLS first flight can lose its leading segments before the bulk flow
        // table has even seen a 1 KiB packet. Match the ADDBA by station address.
        const uint8_t *returning=nullptr;uint64_t latestAgreement=0,latestReply=0;
        for(const auto &early:lane.early){
            if(!early.mask || !lane.recentEarlyRequest(early.address,uint32_t(now/1000000)) ||
               !n.peerReady(h->awdlNativeDiscovery,early.address))continue;
            const auto at=h->awdlNativeDiscovery.incomingOpen(early.address,now);
            if(at>newest){newest=at;opening=early.address;}
            if(returningSender(early.address,now))receiver=early.address;
            const auto reply=handshakeReplyAt(early.address,now);
            if(reply>latestReply){latestReply=reply;if(!incomingSelected)peer=early.address;}
            const auto agreement=h->awdlNativeDiscovery.recentBaAgreement(early.address,now);
            if(agreement>latestAgreement){latestAgreement=agreement;returning=early.address;}
        }
        if(opening)return opening;
        if(incomingSelected)return peer;
        if(receiver && !latestReply)return receiver;
        return peer?peer:returning;
    }
    void configurePeerLane(uint64_t now) {
        using namespace ItlP2p;
        auto &trace=h->awdlListenerContextTrace;
        auto &lane=trace.peerLane;
        auto &n=h->awdlSharedNative;
        using Lane=ListenerContextTrace::PeerLane;
        auto &ring=h->com.txq[IWM_AWDL_PEER_QUEUE];
        if(!n.systemManaged || h->awdlIbssPeerActive() ||
           !ring.desc || !ring.cmd || !h->com.sched_dma.vaddr || ring.queued || ring.cur!=ring.tail ||
           itlSharedManagementTx || trace.residency.blocked() || !stationCurrent() ||
           !h->awdlListenerStation.confirmedPresent(n.ticket))return;
        const auto target=peerLaneTarget(now);
        const bool inactive=!target;
        const bool ready=n.peerReady(h->awdlNativeDiscovery,target?target:n.transferPeer);
        if(lane.disabledSerial==n.ticket.serial || inactive || !ready){
            if(lane.phase==Lane::Ready && retirePeerLane()){
                lane.lastRetireReasons=(lane.disabledSerial==n.ticket.serial?1u:0u)|(inactive?2u:0u)|(!ready?4u:0u);
                lane.recordBaEvent(lane.Retire,0,lane.lastRetireReasons,nullptr,uint32_t(now/1000000));
            }
            return;
        }
        if(lane.matches(n.ticket.serial,target))return;
        if(lane.phase!=Lane::Empty){
            if(!retirePeerLane())return;
            lane.recordBaEvent(lane.Retire,0,8,target,uint32_t(now/1000000));
            lane.lastRetireReasons=8; // Rebind to the selected peer or ticket.
        }
        if(!h->awdlSharedNativeRoleReady())return;
        const auto selected=peerLaneTarget(itlAwdlRocNowNs());
        if(!selected || !n.peerReady(h->awdlNativeDiscovery,selected))return;
        const auto owner=n.ticket.serial;lane.serial=owner;memcpy(lane.address,selected,sizeof(lane.address));
        iwm_scd_txq_cfg_cmd queue={};
        queue.sta_id=IWM_AWDL_PEER_STA;queue.scd_queue=IWM_AWDL_PEER_QUEUE;
        queue.tid=IWM_MAX_TID_COUNT;queue.enable=IWM_SCD_CFG_ENABLE_QUEUE;
        queue.tx_fifo=IWM_TX_FIFO_BE;queue.window=IWM_FRAME_LIMIT;queue.ssn=htole16(uint16_t(ring.cur));
        lane.phase=Lane::Configuring;
        auto result=send(IWM_SCD_QUEUE_CFG,&queue,sizeof(queue));
        if(lane.serial!=owner)return;
        if(result!=SharedReply::Accepted){
            lane.disabledSerial=owner;lane.phase=result==SharedReply::NotSubmitted?Lane::Empty:Lane::Uncertain;return;
        }
        lane.phase=Lane::QueueEnabled;
        const auto current=peerLaneTarget(itlAwdlRocNowNs());
        if(!h->awdlSharedNativeRoleReady() || !current || memcmp(lane.address,current,6) ||
           !n.peerReady(h->awdlNativeDiscovery,lane.address)){
            retirePeerLane();return;
        }
        iwm_add_sta_cmd station={};
        station.sta_id=IWM_AWDL_PEER_STA;station.mac_id_n_color=htole32(n.ticket.mac);
        const auto &ht=n.transferHt;
        const auto caps=listenerRxCaps(n.radioChannel,n.wide80);
        const bool freshHt=n.transferRecent(itlAwdlRocNowNs()) && !memcmp(n.transferPeer,lane.address,6) && ht.fresh(n.ticket.generation,itlAwdlRocNowNs());
        if(caps.enabled() || freshHt){
            // The RX station must match the listener PHY even before the first peer HT advertisement.
            uint32_t flags=freshHt?ht.stationFlags(caps.twoStreams() && caps.enabled()?2:1):0;
            uint32_t mask=IWM_STA_FLG_MIMO_EN_MSK|IWM_STA_FLG_RTS_MIMO_PROT|
                IWM_STA_FLG_MAX_AGG_SIZE_MSK|IWM_STA_FLG_AGG_MPDU_DENS_MSK;
            if(caps.enabled()){
                flags|=IWM_STA_FLG_FAT_EN_80MHZ;mask|=IWM_STA_FLG_FAT_EN_MSK;
                if(!freshHt){
                    if(caps.twoStreams())flags|=IWM_STA_FLG_MIMO_EN_MIMO2;
                    flags|=uint32_t(caps.ampdu&3)<<IWM_STA_FLG_MAX_AGG_SIZE_SHIFT;
                    flags|=uint32_t((caps.ampdu>>2)&7)<<IWM_STA_FLG_AGG_MPDU_DENS_SHIFT;
                }
            }
            station.station_flags=htole32(flags);station.station_flags_msk=htole32(mask);
        }
        station.tid_disable_tx=htole16(0xffff);station.tfd_queue_msk=htole32(1u<<IWM_AWDL_PEER_QUEUE);
        memcpy(station.addr,lane.address,sizeof(station.addr));
        const bool typed=isset(h->com.sc_ucode_api,IWM_UCODE_TLV_API_STA_TYPE);
        if(typed)station.station_type=IWM_STA_LINK;
        result=send(IWM_ADD_STA,&station,typed?sizeof(station):sizeof(iwm_add_sta_cmd_v7));
        if(lane.serial!=owner)return;
        if(result!=SharedReply::Accepted){
            lane.disabledSerial=owner;
            if(result==SharedReply::NotSubmitted)retirePeerLane();else lane.phase=Lane::Uncertain;
            return;
        }
        const auto installedAt=itlAwdlRocNowNs();
        lane.wideTxStation=(le32toh(station.station_flags)&(IWM_STA_FLG_FAT_EN_MSK|IWM_STA_FLG_MIMO_EN_MSK))==
            (IWM_STA_FLG_FAT_EN_80MHZ|IWM_STA_FLG_MIMO_EN_MIMO2);
        lane.phase=Lane::Ready;lane.adoptEarly(uint32_t(installedAt/1000000));++lane.setups;
        if(!n.transferRecent(installedAt) && lane.rxWork())++lane.earlyRxSetups;
    }
    bool quiesceStation() {
        auto &pool=h->awdlListenerStation;const auto &t=h->awdlListenerContextTrace.state.ticket;
        if(!retireResidency())return false;
        flushExpiredManagement();
        if(!retirePeerLane())return false;
        if(!pool.blocks(t))return true;
        if(pool.queueEvidence()==1)return false; // Uncertain hardware writes require stop proof, not a retry.
        if(!pool.queueClear()){
            if(!queueIdle() || queueCommand(false)!=ItlP2p::SharedReply::Accepted)return false;
        }
        if(pool.confirmedPresent(t)){
            iwm_rm_sta_cmd c={};c.sta_id=2;
            if(send(IWM_REMOVE_STA,&c,sizeof(c))!=ItlP2p::SharedReply::Accepted)return false;
        }
        return queueIdle() && pool.setupQueueReady(t);
    }
    bool retireStation() {
        auto &pool=h->awdlListenerStation;const auto &t=h->awdlListenerContextTrace.state.ticket;
        return quiesceStation() && (!pool.blocks(t) || pool.release(t,queueIdle()));
    }
    ItlP2p::SharedReply configureStation() {
        using ItlP2p::SharedReply;
        const auto &t=h->awdlListenerContextTrace.state.ticket;
        // API46 IWM monitor/AUX initializes its queue BEFORE ADD_STA names it.
        if(action==8 || action==9 || action==10 || action==11){
            const auto reply=queueCommand(true);
            if(reply!=SharedReply::Accepted)return reply;
        }
        if(!stationCurrent())return SharedReply::NotSubmitted;
        iwm_add_sta_cmd c={};
        const auto bytes=ItlP2p::listenerStation(c,t,isset(h->com.sc_ucode_api,IWM_UCODE_TLV_API_STA_TYPE),action>=8);
        return bytes?send(IWM_ADD_STA,&c,bytes):SharedReply::NotSubmitted;
    }
    bool stationTrial() {
        using ItlP2p::SharedReply;
        auto &pool=h->awdlListenerStation;const auto &t=h->awdlListenerContextTrace.state.ticket;
        if(action>=9 && (!stationCurrent() || applyPower()!=SharedReply::Accepted))return false;
        if(!stationCurrent() || !isset(h->com.sc_enabled_capa,IWM_UCODE_TLV_CAPA_DQA_SUPPORT) || !pool.acquire(t,queueIdle()))return false;
        const auto reply=configureStation();
        if(reply==SharedReply::Unknown)return false;
        const bool transmitted=reply==SharedReply::Accepted && (action<9 || ((action==10 || action==11)?controlTrial():managementTrial()));
        const bool removed=retireStation();return transmitted && removed && stationCurrent();
    }
    bool managementTrial(const uint8_t *frame=nullptr,size_t length=0){
        const bool prepared=frame && length>40 && itlSharedManagementTx && itlSharedManagementTx->hal==h &&
            itlSharedManagementTx->calls==1 && itlSharedManagementTx->held && !itlSharedManagementTx->evidence.owner.pending;
        auto &receipt=h->awdlListenerContextTrace.management;
        if(itlSharedManagementTx && !prepared)return false;
        receipt={};
        const auto reasons=stationReasons();
        if(reasons){receipt.error=reasons==64?receipt.ScanDeferred:receipt.StationChanged;return false;}
        if(!activeTransmitAllowed()){receipt.error=receipt.ChannelDenied;return false;}
        auto p=prepared?itlSharedManagementTx:new ItlSharedManagementTx(h);if(!p)return false;
        itlSharedManagementTx=p;++p->calls;uint8_t source[6]={};bool sent=false;
        p->probe149=probe149;p->native149=native149;
        if(address(source)){
            if(frame)sent=p->startFrame(h->awdlListenerContextTrace.state.ticket,source,targetChannel,frame,length);
            else if(h->iwm_nic_lock(&h->com)){
                const auto gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
                sent=p->start(h->awdlListenerContextTrace.state.ticket,source,gp2,targetChannel);
            }
        }else p->evidence.error=stationReasons()==64?receipt.ScanDeferred:receipt.SourceChanged;
        if(sent && p->evidence.frameControl==8 && p->evidence.requestedRate)tryNativeFollower(*p,source);
        if(sent && p->queueId==IWM_AWDL_AGG_QUEUE && (!p->pair || p->pair->notifiedCount!=p->pair->count)){
            p->doorbell();
            if(p->pair)p->pair->notifiedCount=p->pair->count;
        }
        const bool probe=h->awdlListenerContextTrace.action==12;
        const bool warmup=(h->awdlListenerContextTrace.action==11 || h->awdlListenerContextTrace.action==13 || h->awdlListenerContextTrace.action==14) && p->evidence.frameBytes==40;
        if(sent && action==11)h->awdlListenerContextTrace.control.captureWitness(
            p->evidence.residencyUid,p->evidence.residencyFragment,p->evidence.residencyWitnessGp2,p->evidence.residencyReceiveRequired);
        if(action!=11)p->publish();
        const auto &residency=h->awdlListenerContextTrace.residency;
        const uint64_t eventDurationNs=residency.count?ItlP2p::ListenerTimeEvent::read(residency.events[residency.count-1].add+28)*1024000ULL:0;
        const bool baControl=ItlAwdl::baControl(frame,length);
        bool expired=false;
        while(sent && p->evidence.owner.pending && !p->stopped && stationCurrent()){
            auto &event=h->awdlListenerContextTrace.residency;
            if((baControl || length>40 || probe || warmup) && event.same(p->ticket) && event.count && (event.events[event.count-1].endWhilePending || p->evidence.residencyRevoked)){
                expired=true;
                flushExpiredManagement();
            }
            const auto now=itlAwdlRocNowNs();
            if(action==11 && event.count && now>=event.events[event.count-1].startNs+eventDurationNs){
                expired=true;flushExpiredManagement();
            }
            if(!p->evidence.owner.pending || p->stopped || now>=p->evidence.owner.deadlineNs)break;
            if(!expired && p->pair && p->pair->refillReady){
                p->pair->refillReady=false;
                if(!p->pair->refillClosed && p->pair->owns(*p))tryNativeFollower(*p,source);
            }
            // Completion and fragment notifications share this gate. The whole-event
            // limit also bounds waiting when a fragment END notification is missing.
            uint64_t deadline;
            if(action==11 && !expired)nanoseconds_to_absolutetime(event.events[event.count-1].startNs+eventDurationNs,&deadline);
            else clock_interval_to_deadline(20,kMillisecondScale,&deadline);
            const auto r=h->getMainCommandGate()->commandSleep(p,deadline,THREAD_UNINT);
            if(r!=THREAD_TIMED_OUT && r!=THREAD_AWAKENED)break;
        }
        // Timeout/cancel closes admission but cannot release DMA. Late reply or physical stop can.
        if(p->evidence.owner.pending){p->schedulerSnapshot(1);p->evidence.owner.quarantine();p->evidence.error=124;}
        const bool eventExpired=(baControl || length>40 || warmup) && h->awdlListenerContextTrace.residency.count &&
            h->awdlListenerContextTrace.residency.events[h->awdlListenerContextTrace.residency.count-1].endWhilePending;
        const bool timely=((length==40 && !probe && !warmup) || (action==11?p->evidence.residencyCompletion && !p->evidence.residencyRevoked:
            h->awdlListenerContextTrace.residency.completionInWindow(p->evidence.completedNs)));
        if(action==11 && !timely && p->evidence.reclaimed)p->evidence.error=131;
        const bool windowOk=p->pair?p->evidence.residencyCompletion && !p->evidence.residencyRevoked:timely && !expired && !eventExpired;
        const bool ok=sent && windowOk && p->evidence.reclaimed==1 &&
            ((p->evidence.status&255)==1 || (p->evidence.status&255)==2);
        p->publish();--p->calls;return ok;
    }
    bool prepareControl(const uint8_t *frame,size_t bytes,bool captureScheduler=true,bool singleInShortGrant=false){
        if(itlSharedManagementTx)return false;uint8_t source[6];if(!address(source))return false;
        auto p=new ItlSharedManagementTx(h);if(!p)return false;
        itlSharedManagementTx=p;++p->calls;
        h->awdlListenerContextTrace.management={};
        p->native149=native149;p->singleInShortGrant=singleInShortGrant;
        const bool ready=p->prepareControl(h->awdlListenerContextTrace.state.ticket,source,targetChannel,frame,bytes);
        // Baseline precedes fresh construction; a live NORMAL ROC needs no second event.
        if(ready && action==11 && captureScheduler)p->schedulerSnapshot(0);
        if(action!=11 || !ready)p->publish();
        return ready;
    }
    void releaseControl(){
        auto p=itlSharedManagementTx;if(!p || p->hal!=h || p->calls>1)return;
        if(p->calls)--p->calls;
        if(!p->evidence.owner.pending){itlSharedManagementTx=nullptr;delete p;}
    }
    bool recoverAdmission(){
        auto &e=h->awdlListenerContextTrace.residency;const auto &t=h->awdlListenerContextTrace.state.ticket;
        auto p=itlSharedManagementTx;
        if(!p || p->hal!=h || p->calls!=1 || p->evidence.owner.pending || !e.count || !e.same(t))return false;
        auto &last=e.events[e.count-1];unsigned tx=0;
        for(unsigned i=0;i<e.count;++i)if(ItlP2p::ListenerTimeEvent::read(e.events[i].add+8)==9)++tx;
        const bool normal=action==11 && ItlP2p::ListenerTimeEvent::read(last.add+8)==4;
        const auto &control=h->awdlListenerContextTrace.control;
        const bool refused=action==11 && ItlP2p::ListenerTimeEvent::read(last.add+8)==9 && !last.starts && last.startWaitReason==5 &&
            control.active && control.warmupDone && !control.reason && !control.schedule.pending &&
            !p->evidence.owner.attempted && !p->evidence.submittedNs;
        if((last.starts!=1 && !refused) || (normal?(!e.nativeData && e.count>=ItlP2p::ListenerTimeEvent::ReceiveBudget):
            (ItlP2p::ListenerTimeEvent::read(last.add+8)!=9 || (!e.nativeData && tx>=ItlP2p::ListenerTimeEvent::TransmitBudget && !refused))))return false;
        releaseControl();
        if(!retireResidency() || last.phase!=ItlP2p::ListenerTimeEvent::Ended || last.ends!=1 ||
           !stationCurrent() || !h->awdlSharedMacResources.current(t,ledger(),generation(),dmaEpoch()))return false;
        if(refused && !e.retiredStartRefusal())return false;
        last.recovered=refused?2:1;return true; // No TX was submitted; the next window still needs its own START.
    }
    bool controlTrial(){
        auto &c=h->awdlListenerContextTrace.control;const auto ticket=h->awdlListenerContextTrace.state.ticket;
        auto &residency=h->awdlListenerContextTrace.residency;
        uint8_t source[6];if((targetChannel!=6 && !(targetChannel==149 && (probe149 || h->awdlListenerContextTrace.action==14))) || !address(source) || !residency.reset(ticket) || !c.open(ticket,source,itlAwdlRocNowNs()))return false;
        c.radioChannel=uint8_t(targetChannel);c.wide80=initialWide;c.ht40=listenerHt40(targetChannel,initialWide);c.rxCaps=listenerRxCaps(targetChannel,initialWide);
        c.nativeIdentity=(h->awdlListenerContextTrace.action==13 || h->awdlListenerContextTrace.action==14);
        residency.nativeData=h->awdlListenerContextTrace.action==14; // The same shared ticket owns qualification and BSD history.
        if(auto controller=h->getController())controller->removeProperty("AWDLListenerManagementSubmission");
        auto &rx=h->awdlListenerRx;rx.sampling=true;rx.startedNs=itlAwdlRocNowNs();
        const bool probe=h->awdlListenerContextTrace.action==12;
        bool probePassed=false;
        bool bootstrap=action==11;
        while(itlAwdlRocNowNs()<c.endNs){
            if(!stationCurrent() || !activeTransmitAllowed() || !h->awdlSharedMacResources.current(ticket,ledger(),generation(),dmaEpoch())){c.reason=1;break;}
            const bool qualifying=c.qualificationDue();
            if(qualifying){
                const auto result=dataTrial();
                if(result!=ItlP2p::SharedControlSession::Qualification::Deferred){
                    if(result==ItlP2p::SharedControlSession::Qualification::Failed)c.reason=11;
                    c.stopReason=ItlP2p::SharedControlSession::DataQualification;break;
                }
            }
            const auto before=itlAwdlRocNowNs();
            if(!qualifying && h->iwm_nic_lock(&h->com)){
                const auto gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
                const auto now=itlAwdlRocNowNs();uint8_t frame[ItlAwdl::kLinkIdentityLength];size_t bytes=0;ItlAwdl::FixedControlView proof;
                if(probe && residency.mayTransmit(ticket,gp2)){
                    auto &event=residency.events[residency.count-1];
                    event.admissionStage=6; // Witnessed transport probe with no sync countdown.
                    event.admissionGp2=gp2;event.admissionBeforeNs=before;event.admissionAfterNs=now;
                    uint8_t probeWire[40];
                    probePassed=ItlAwdl::buildAuxTxProbe(source,gp2,probeWire) && managementTrial(probeWire,sizeof(probeWire));
                    if(!probePassed)c.reason=3;
                    break;
                }
                if(!probe && c.build(generation(),dmaEpoch(),gp2,before,now,source,frame,sizeof(frame),bytes,proof) &&
                   (action!=11 || c.warmupDone || (residency.count && residency.events[residency.count-1].uidKnown &&
                    !c.deferWarmupToNextEvent(residency.uid(),residency.events[residency.count-1].fragmentSerial) &&
                    residency.mayTransmit(ticket,gp2,false)))){
                    if(action==11 && !c.warmupDone){
                        auto &event=residency.events[residency.count-1];
                        event.admissionStage=6;event.admissionGp2=gp2;
                        event.admissionBeforeNs=before;event.admissionAfterNs=now;
                        uint8_t wire[40];
                        if(!ItlAwdl::buildAuxTxProbe(source,gp2,wire) || !c.beginWarmup(wire,now)){c.reason=10;break;}
                        const bool sent=managementTrial(wire,sizeof(wire));
                        const bool completed=c.completeWarmup(h->awdlListenerContextTrace.management);
                        releaseControl();
                        if(!sent || !completed){c.reason=10;break;}
                        bootstrap=false;
                        continue; // Formal countdowns are constructed again after queue service.
                    }
                    if(!retireResidency()){c.reason=6;break;}
                    if(action!=11)bootstrap=false;
                    if(!residency.nativeData && residency.count>=ItlP2p::ListenerTimeEvent::Capacity){c.stopReason=ItlP2p::SharedControlSession::ReceiveLimit;break;}
                    if(!roomResidency()){c.reason=6;break;}
                    if(action==11 && !residency.nativeData){unsigned transmitEvents=0;
                        for(unsigned i=0;i<residency.count;++i)if(ItlP2p::ListenerTimeEvent::read(residency.events[i].add+8)==9)++transmitEvents;
                        if(transmitEvents>=ItlP2p::ListenerTimeEvent::TransmitBudget){c.stopReason=ItlP2p::SharedControlSession::TransmitLimit;break;}}
                    if(!prepareControl(frame,bytes)){c.reason=8;break;}
                    // The first build is only eligibility. Firmware may postpone the event.
                    const auto previousEvents=residency.count;const auto requested=itlAwdlRocNowNs();
                    const bool started=acquireResidency(gp2);
                    if(residency.count==previousEvents){c.reason=9;break;}
                    auto &admission=residency.events[residency.count-1];
                    admission.admissionBeforeNs=requested;admission.admissionAfterNs=itlAwdlRocNowNs();
                    if(!started){admission.admissionStage=1;if(recoverAdmission())continue;c.reason=6;break;}
                    const auto freshBefore=itlAwdlRocNowNs();
                    admission.admissionBeforeNs=freshBefore;
                    if(!h->iwm_nic_lock(&h->com)){admission.admissionStage=2;admission.admissionAfterNs=itlAwdlRocNowNs();c.reason=6;break;}
                    const auto freshGp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
                    const auto freshNow=itlAwdlRocNowNs();
                    admission.admissionAfterNs=freshNow;admission.admissionGp2=freshGp2;
                    if(!residency.mayTransmit(ticket,freshGp2,false)){
                        admission.admissionStage=3;
                        if(uint32_t(freshGp2-admission.startGp2)<0x80000000u && recoverAdmission())continue;
                        c.reason=6;break;}
                    if(!c.build(generation(),dmaEpoch(),freshGp2,freshBefore,freshNow,source,frame,sizeof(frame),bytes,proof,&admission.buildFailure)){
                        admission.admissionStage=4;
                        if((admission.buildFailure==3 || (action==11 && admission.buildFailure==5)) && freshNow>=freshBefore && recoverAdmission())continue;
                        c.reason=6;break;
                    }
                    admission.admissionStage=5;
                    residency.frameUid[c.count]=residency.uid();
                    if(!c.publish(frame,bytes,proof,freshNow)){c.reason=2;break;}
                    const bool sent=managementTrial(frame,bytes);
                    const bool completed=c.complete(h->awdlListenerContextTrace.management);
                    releaseControl();
                    auto p=itlSharedManagementTx;
                    if(p && p->hal==h && !p->calls && !p->held && !p->evidence.owner.pending){itlSharedManagementTx=nullptr;delete p;}
                    if(!sent || !completed){c.reason=3;break;}
                    if(c.qualificationDue()){bootstrap=false;continue;}
                    if(c.count>=ItlP2p::SharedControlSession::Capacity){
                        bootstrap=false;
                        if(action==11){c.stopReason=ItlP2p::SharedControlSession::FrameLimit;break;}
                    }
                }
            }
            if(action==11 && !probe && !c.warmupDone && c.lastBuildFailure==5)c.resetWarmupAdmission();
            // Consume a final received MIF before testing whether another RX event is available.
            if((qualifying || bootstrap || (action==11 && !probe && c.warmupDone && c.lastBuildFailure==5)) && !acquireReceiveResidency()){
                const auto *last=residency.count?&residency.events[residency.count-1]:nullptr;
                const bool refused=last && last->recovered==2 && residency.retiredStartRefusal();
                const bool retired=last && stationCurrent() &&
                    h->awdlSharedMacResources.current(ticket,ledger(),generation(),dmaEpoch()) &&
                    !residency.blocked() && last->phase==ItlP2p::ListenerTimeEvent::Ended &&
                    (last->starts==1 || refused) && last->ends==1 && !last->fragmentFaults &&
                    !last->unexpectedFragments && !last->notificationDropped;
                if(!probe && retired && !residency.nativeData && residency.count>=ItlP2p::ListenerTimeEvent::ReceiveBudget)c.stopReason=ItlP2p::SharedControlSession::ReceiveLimit;
                else if(!probe && retired && !receiveResidencyFits())c.stopReason=ItlP2p::SharedControlSession::SessionLimit;
                else c.reason=7;
                break;
            }
            uint64_t deadline;clock_interval_to_deadline(5,kMillisecondScale,&deadline);
            const auto sleep=h->getMainCommandGate()->commandSleep(&c,deadline,THREAD_UNINT);
            if(sleep!=THREAD_TIMED_OUT && sleep!=THREAD_AWAKENED){c.reason=4;break;}
        }
        releaseControl();
        if(!probe && !c.reason && c.stopReason==ItlP2p::SharedControlSession::NoStop)c.stopReason=ItlP2p::SharedControlSession::SessionLimit;
        if(c.qualificationDue() && !h->awdlListenerContextTrace.dataPassed && !c.reason)c.reason=11;
        const bool closed=probe?probePassed:c.close();
        bool ok=closed && (!c.nativeIdentity || h->awdlListenerContextTrace.dataPassed);
        if(ok && h->awdlListenerContextTrace.action==14)ok=nativeTrial();
        if(probe){c.active=false;c.schedule.stop();}rx.sampling=false;rx.endedNs=itlAwdlRocNowNs();rx.stopReason=c.reason;
        h->awdlListenerContextPublish();return ok;
    }
    bool nativeTrial();
    ItlP2p::SharedReply nativeRetune(unsigned channel);
    bool nativeControlFrame(unsigned,uint32_t,uint64_t,uint64_t,ItlAwdl::SelfControlEvidence &);
    void publishNativeAwWindow(uint32_t);
    void tryNativeFollower(ItlSharedManagementTx &,const uint8_t *);
    void finishNativeFollower();
    void noteNativeReceiveGrant(uint64_t);
    void accountNativeReceipt(unsigned,const ItlP2p::SharedManagementTx &,bool,ItlP2p::SharedManagementTx::AckResult);
    bool nativeSend(unsigned);
    const uint8_t *nativeUmiPeer() const {
        const auto &n=h->awdlSharedNative;
        const auto &u=gItlNativeUmi;
        return u.waiting(h,n.epoch) && !u.flight && n.peerReady(h->awdlNativeDiscovery,u.peer)?u.peer:nullptr;
    }
    __attribute__((noinline)) bool serviceNativeUmi() {
        auto &u=gItlNativeUmi;
        auto &n=h->awdlSharedNative;
        auto &event=h->awdlListenerContextTrace.residency;
        if(!u.waiting(h,n.epoch) || u.flight || itlSharedManagementTx ||
           !event.eventSubmissionCurrent(event.uid(),2) || !h->awdlSharedNativeRoleReady(true) ||
           !n.peerReady(h->awdlNativeDiscovery,u.peer) || !stationCurrent() ||
           !h->iwm_nic_lock(&h->com))return false;
        const auto gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);
        h->iwm_nic_unlock(&h->com);
        const auto now=itlAwdlRocNowNs();
        uint32_t remaining=0;
        if(now>=u.deadlineNs || !event.mayTransmit(n.ticket,gp2,false,ItlIbss::kListenerTxLifetimeUs) ||
           n.dataVisitDelay(u.peer,gp2,now,0,&remaining)!=0 || remaining<ItlIbss::kListenerTxLifetimeUs)return false;
        const auto epoch=n.epoch;
        const auto token=u.queued;
        const auto uid=event.uid();
        if(!ItlAwdl::buildNativeUmiFrame(u.peer,n.local,u.payload,u.length,gp2,n.controlSequence,
                                         n.frame,sizeof(n.frame),n.frameBytes))return false;
        n.preparedServiceRevision=0;
        u.flight=true;
        managementTrial(n.frame,n.frameBytes);
        const auto &receipt=h->awdlListenerContextTrace.management;
        const bool submitted=receipt.submittedNs && receipt.residencyUid==uid && receipt.owner.attempted;
        const bool acked=submitted && receipt.ackResult(n.ticket.generation,n.ticket.dmaEpoch,n.ticket.serial)==
            ItlP2p::SharedManagementTx::AckResult::Acked;
        const uint32_t status=receipt.status;
        releaseControl();
        if(u.waiting(h,epoch) && u.queued==token){
            if(submitted){
                n.controlSequence=uint16_t((n.controlSequence+1)&4095);
                // An unreclaimed descriptor belongs to recovery until the ring is idle again.
                if(!itlSharedManagementTx)itlSharedUmiFinish(h->getController(),h,epoch,token,true,acked,status);
            }else u.flight=false;
        }
        return submitted;
    }
    // Keep qualifier temporaries off the nested native TX stack.
    __attribute__((noinline)) ItlP2p::SharedControlSession::Qualification dataTrial(){
        using Result=ItlP2p::SharedControlSession::Qualification;
        auto &trace=h->awdlListenerContextTrace;auto &c=trace.control;auto &e=trace.residency;const auto &ticket=trace.state.ticket;
        uint8_t local[6];ItlAwdl::FixedControlView peer;trace.dataAttempted=trace.dataPassed=false;
        auto defer=[&](uint32_t stage){
            c.qualificationStage=stage;
            auto p=itlSharedManagementTx;
            if(trace.action!=14 || !e.nativeData || (p && (p->evidence.owner.attempted || p->evidence.owner.pending)))return Result::Failed;
            releaseControl();
            if(itlSharedManagementTx || !retireResidency() || !queueIdle() || !endpoint.current() || !stationCurrent() ||
               !h->awdlSharedMacResources.current(ticket,ledger(),generation(),dmaEpoch()) || !e.same(ticket) ||
               e.blocked() || e.physicalStops || !e.count)return Result::Failed;
            auto &last=e.events[e.count-1];const bool refused=e.retiredStartRefusal();
            if(!refused && (last.phase!=ItlP2p::ListenerTimeEvent::Ended || last.starts!=1 || last.ends!=1 ||
               last.fragmentFaults || last.unexpectedFragments || last.notificationDropped ||
               (ItlP2p::ListenerTimeEvent::read(last.add+8)!=4 && ItlP2p::ListenerTimeEvent::read(last.add+8)!=9) ||
               (ItlP2p::ListenerTimeEvent::read(last.add+8)==9 && last.failures)))return Result::Failed;
            if(refused){last.recovered=2;++c.qualificationRefusals;}
            ++c.qualificationDeferrals;return Result::Deferred;
        };
        c.qualificationStage=1;
        if(!c.nativeIdentity || !endpoint.current() || !stationCurrent() || !address(local))return Result::Failed;
        c.qualificationStage=2;if(!retireResidency() || !roomResidency())return Result::Failed;
        c.qualificationStage=3;const auto now=itlAwdlRocNowNs();
        const uint64_t handoff=trace.action==14?ItlAwdl::kSelfControlHorizonNs:0;
        if(now>=c.endNs || c.endNs-now<=handoff || !h->iwm_nic_lock(&h->com))return Result::Failed;
        const auto gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
        size_t bytes=0;ItlAwdl::NativePeerKey key;key.generation=generation();key.epoch=1;
        if(!c.model.view(generation(),gp2,itlAwdlRocNowNs(),peer))return defer(4);
        memcpy(key.mac,peer.source,6);c.qualificationStage=5;
        if(!ItlAwdl::nativePeerIpv6FromMac(key.mac,key.ip) ||
           !ItlAwdl::nativePeerProbeFrame(key,local,9,9,trace.dataWire,sizeof(trace.dataWire),bytes) ||
           !prepareControl(trace.dataWire,bytes))return Result::Failed;
        c.qualificationStage=6;if(!acquireResidency(gp2))return defer(6);
        c.qualificationStage=7;if(!h->iwm_nic_lock(&h->com))return Result::Failed;
        const auto fresh=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
        ItlAwdl::FixedControlView currentPeer;c.qualificationStage=8;
        const auto checked=itlAwdlRocNowNs();
        if(!endpoint.current() || !stationCurrent() || checked>=c.endNs || c.endNs-checked<=handoff)return Result::Failed;
        if(!c.model.view(generation(),fresh,itlAwdlRocNowNs(),currentPeer))return defer(9);
        if(memcmp(currentPeer.source,key.mac,6))return defer(10);
        if(!e.mayTransmit(ticket,fresh,false))return defer(11);
        trace.dataAttempted=true;
        trace.dataPassed=managementTrial(trace.dataWire,bytes);
        c.qualificationStage=trace.dataPassed?12:13;
        releaseControl();return trace.dataPassed?Result::Passed:Result::Failed;
    }
    bool flushExpiredManagement() {
        auto p=itlSharedManagementTx;auto &event=h->awdlListenerContextTrace.residency;
        if(!p || p->hal!=h || !p->evidence.owner.pending || !event.same(p->ticket) ||
           !event.beginFlush(p->ticket,reinterpret_cast<uintptr_t>(current_thread()),itlAwdlRocNowNs(),p->evidence.residencyRevoked,p->queueId))return false;
        static_assert(sizeof(iwm_tx_path_flush_cmd_v1)==8 && IWM_DUMP_TX_FIFO_FLUSH==2,"native queue flush ABI");
        ++p->calls;
        ItlP2p::SharedMacResources::CommandScope scope(h->awdlSharedMacResources,p->ticket,ledger(),generation(),dmaEpoch(),reinterpret_cast<uintptr_t>(current_thread()));
        if(scope)p->evidence.flushSubmittedNs=itlAwdlRocNowNs();
        const int error=scope?h->iwm_flush_tx_path(&h->com,1<<p->queueId):EBUSY;
        const bool receipt=event.finishFlush(error,generation(),dmaEpoch());
        --p->calls;return receipt; // Flush ACK never authorizes DMA reclamation.
    }
    bool sendResidency(bool remove) {
        static_assert(sizeof(iwm_time_event_cmd)==36 && sizeof(iwm_time_event_resp)==16,"legacy event ABI");
        static_assert(IWM_TIME_EVENT_CMD==ItlP2p::ListenerTimeEvent::Command &&
            IWM_TE_P2P_CLIENT_ASSOC==9 && IWM_TE_P2P_DEVICE_DISCOVERABLE==4 && IWM_T2_V2_START_IMMEDIATELY==(1<<11),"event command/policy ABI");
        auto &trace=h->awdlListenerContextTrace;auto &e=trace.residency;const auto &t=trace.state.ticket;
        ItlP2p::SharedMacResources::CommandScope scope(h->awdlSharedMacResources,t,ledger(),generation(),dmaEpoch(),reinterpret_cast<uintptr_t>(current_thread()));
        iwm_host_cmd cmd={};cmd.id=IWM_TIME_EVENT_CMD;cmd.flags=IWM_CMD_WANT_RESP;
        cmd.data[0]=remove?e.events[e.count-1].remove:e.events[e.count-1].add;cmd.len[0]=36;
        cmd.resp_pkt_len=sizeof(iwm_rx_packet)+sizeof(iwm_time_event_resp);
        const int error=scope?h->iwm_send_cmd(&h->com,&cmd):EBUSY;
        const size_t bytes=cmd.resp_pkt?sizeof(cmd.resp_pkt->len_n_flags)+iwm_rx_packet_len(cmd.resp_pkt):0;
        const bool accepted=e.finish(error,cmd.resp_pkt,bytes,generation(),dmaEpoch());
        if(cmd.resp_pkt)h->iwm_free_resp(&h->com,&cmd);
        return accepted;
    }
    bool waitResidency(bool start) {
        auto &e=h->awdlListenerContextTrace.residency;const auto &t=h->awdlListenerContextTrace.state.ticket;
        const auto duration=e.count?ItlP2p::ListenerTimeEvent::read(e.events[e.count-1].add+28):0;
        const bool receive=e.count && ItlP2p::ListenerTimeEvent::read(e.events[e.count-1].add+8)==4;
        const uint64_t scheduleTu=receive?duration*(ItlP2p::ListenerTimeEvent::ReceiveFragments?ItlP2p::ListenerTimeEvent::ReceiveFragments:1)+ItlP2p::ListenerTimeEvent::read(e.events[e.count-1].add+16):duration;
        const auto deadlineNs=itlAwdlRocNowNs()+100000000ULL+(start?0:scheduleTu*1024000ULL);
        auto finish=[&](unsigned reason,unsigned station=0,unsigned sleep=0){
            if(start && e.count){auto &event=e.events[e.count-1];event.startWaitReason=reason;
                event.startWaitStation=station;event.startWaitSleep=sleep;event.startWaitPhase=event.phase;event.startWaitNs=itlAwdlRocNowNs();}
            return reason==1;
        };
        while(e.blocks(t) && itlAwdlRocNowNs()<deadlineNs) {
            const auto &event=e.events[e.count-1];
            if(!h->awdlSharedMacResources.current(t,ledger(),generation(),dmaEpoch()))return finish(2);
            bool pendingMac=false;
            const auto reasons=start?stationReasons(&pendingMac):0;
            // An ordinary station command can complete while this gate sleeps.
            // Keep waiting under the event deadline and require fresh proof after wake.
            if(reasons && !(reasons==256 && pendingMac && e.nativeData))return finish(3,reasons);
            if(start && !reasons && event.phase==ItlP2p::ListenerTimeEvent::Running && !event.failures)return finish(1);
            if(start && event.phase==ItlP2p::ListenerTimeEvent::Uncertain)return finish(4);
            if(start && event.failures)return finish(5);
            uint64_t deadline;clock_interval_to_deadline(1,kMillisecondScale,&deadline);
            const auto result=h->getMainCommandGate()->commandSleep(&e,deadline,THREAD_UNINT);
            if(result!=THREAD_TIMED_OUT && result!=THREAD_AWAKENED)return finish(6,0,result);
        }
        if(start)return finish(e.blocked()?7:8);
        return !e.blocks(t);
    }
    bool beginResidency(bool receive,bool dataReceive=false,bool bulkTx=false) {
        auto &e=h->awdlListenerContextTrace.residency;const auto &t=h->awdlListenerContextTrace.state.ticket;
        if(!stationCurrent())return false;
        uint32_t gp2=0;
        if(e.nativeData){
            if(!h->iwm_nic_lock(&h->com))return false;
            gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
        }
        return e.beginAdd(t,reinterpret_cast<uintptr_t>(current_thread()),itlAwdlRocNowNs(),receive,e.nativeData?&gp2:nullptr,dataReceive,bulkTx);
    }
    bool roomResidency() {
        auto &e=h->awdlListenerContextTrace.residency;const auto &t=h->awdlListenerContextTrace.state.ticket;
        if(e.count<ItlP2p::ListenerTimeEvent::Capacity)return true;
        return stationCurrent() && h->awdlSharedMacResources.current(t,ledger(),generation(),dmaEpoch()) &&
            !itlSharedManagementTx && e.reuseHistory(t,queueIdle());
    }
    bool receiveResidencyFits(){
        const auto &control=h->awdlListenerContextTrace.control;const auto now=itlAwdlRocNowNs();
        return !control.active || (now<control.endNs &&
            control.endNs-now>ItlAwdl::kSelfControlHorizonNs+ItlP2p::ListenerTimeEvent::ReceiveDurationTu*1024000ULL);
    }
    bool recoverShortReceiveRefusal(uint64_t requestedAfter) {
        auto &e=h->awdlListenerContextTrace.residency;const auto &t=h->awdlListenerContextTrace.state.ticket;
        if(!e.count || !e.same(t) || !e.nativeData || itlSharedManagementTx)return false;
        auto &last=e.events[e.count-1];
        // Recheck authorization after END if the link briefly lost authorization during START.
        if(last.startWaitReason==3 && last.startWaitStation==8 && last.requestedNs>=requestedAfter && !last.recovered){
            if(!waitResidency(false) || !e.retiredShortReceiveRefusal() || itlSharedManagementTx ||
               !h->awdlSharedMacResources.current(t,ledger(),generation(),dmaEpoch()) ||
               !stationCurrent() || !queueIdle())return false;
            last.recovered=3;return true;
        }
        if(last.startWaitReason==3 && last.startWaitStation==64 && last.requestedNs>=requestedAfter && !last.recovered){
            // A scan can win the gate while a NORMAL ROC has already started.
            // Wait for the firmware END; a scan reason alone never retires an event.
            if(!waitResidency(false) || itlSharedManagementTx ||
               !h->awdlSharedMacResources.current(t,ledger(),generation(),dmaEpoch()) || !queueIdle())return false;
            if(t.separate && t.homePhy==ItlP2p::Invalid){
                if(!e.retiredDetachedReceive())return false;
                last.recovered=last.starts?4:3;return true;
            }
            if(e.retiredScanReceive()){last.recovered=4;return true;}
            if(e.retiredShortReceiveRefusal()){last.recovered=3;return true;}
            return false;
        }
        // A complete short ROC can start and finish before the waiter re-enters the gate.
        if(last.requestedNs>=requestedAfter && !last.recovered &&
           last.startWaitReason==8 && last.startWaitPhase==ItlP2p::ListenerTimeEvent::Ended &&
           !last.startWaitStation && last.startWaitNs>=last.endNs && last.notificationCount==2 &&
           ItlP2p::ListenerTimeEvent::read(last.add+28)==ItlP2p::ListenerTimeEvent::DataReceiveTu &&
           e.retiredScanReceive() && stationCurrent() &&
           h->awdlSharedMacResources.current(t,ledger(),generation(),dmaEpoch()) && queueIdle()){
            last.recovered=4;return true;
        }
        if(last.requestedNs<requestedAfter || last.recovered || last.starts ||
           (last.startWaitReason!=5 && last.startWaitReason!=8) ||
           ItlP2p::ListenerTimeEvent::read(last.add+8)!=4)return false;
        const auto duration=ItlP2p::ListenerTimeEvent::read(last.add+28);
        const bool longReceive=native149 && duration==ItlP2p::ListenerTimeEvent::ReceiveDurationTu;
        if(!longReceive && duration!=ItlP2p::ListenerTimeEvent::DataReceiveTu)return false;
        // A scan can start while waiting for END after the refused START.
        // The caller waits for the station to recover before scheduling another visit.
        if(!waitResidency(false) || !(longReceive?e.retiredTwoFragmentRefusal(ItlP2p::ListenerTimeEvent::ReceiveDurationTu):e.retiredShortReceiveRefusal()) || itlSharedManagementTx ||
           (stationReasons()&~uint32_t(64)) || !h->awdlSharedMacResources.current(t,ledger(),generation(),dmaEpoch()) ||
           !queueIdle())return false;
        last.recovered=3;return true;
    }
    bool acquireReceiveResidency(bool dataReceive=false) {
        auto &e=h->awdlListenerContextTrace.residency;
        if(action!=11 || !stationCurrent())return false;
        if(e.count){const auto &last=e.events[e.count-1];
            // A failed fragment can precede EVENT_END. Wait for actual retirement
            // before deciding whether another ROC may start.
            if(last.phase==ItlP2p::ListenerTimeEvent::Running && last.starts==1 && last.failures &&
               ItlP2p::ListenerTimeEvent::read(last.add+8)==4 && !last.fragmentFaults &&
               !last.unexpectedFragments && !last.notificationDropped && !retireResidency())return false;
            const auto type=ItlP2p::ListenerTimeEvent::read(last.add+8);
            if(type==9 && last.phase==ItlP2p::ListenerTimeEvent::Running && !retireResidency())return false;
            if(last.phase==ItlP2p::ListenerTimeEvent::Ended){
                const bool refused=type==9 && last.recovered==2 && e.retiredStartRefusal();
                const bool retiredRx=((last.recovered==3 || last.recovered==4) && e.retiredDetachedReceive()) ||
                    (last.recovered==3 && (e.retiredShortReceiveRefusal() ||
                     (native149 && e.retiredTwoFragmentRefusal(ItlP2p::ListenerTimeEvent::ReceiveDurationTu))));
                if(!retiredRx && ((last.starts!=1 && !refused) || last.ends!=1 || (type!=4 && type!=9) ||
                   last.fragmentFaults || last.unexpectedFragments || last.notificationDropped))return false;
            }else if(last.phase!=ItlP2p::ListenerTimeEvent::CancelledBeforeStart &&
                (last.failures || last.phase==ItlP2p::ListenerTimeEvent::Refused || last.phase==ItlP2p::ListenerTimeEvent::Uncertain))return false;
            if(last.phase==ItlP2p::ListenerTimeEvent::Running && ItlP2p::ListenerTimeEvent::read(last.add+8)==4)return true;
            if(e.blocked())return false;
        }
        if(!receiveResidencyFits())return false;
        if(!roomResidency() || !beginResidency(true,dataReceive))return false;
        if(!sendResidency(false)){auto &last=e.events[e.count-1];last.startWaitReason=9;
            last.startWaitPhase=last.phase;last.startWaitNs=itlAwdlRocNowNs();return false;}
        return waitResidency(true);
    }
    bool acquireResidency(uint32_t gp2,bool bulkTx=false) {
        auto &e=h->awdlListenerContextTrace.residency;const auto &t=h->awdlListenerContextTrace.state.ticket;
        if(e.mayTransmit(t,gp2))return true;
        // Finish the previous nonfragmented window before requesting another.
        if(e.blocks(t) && !waitResidency(false))return false;
        if(!beginResidency(false,false,bulkTx) || !sendResidency(false))return false;
        return waitResidency(true);
    }
    bool retireResidency() {
        auto &e=h->awdlListenerContextTrace.residency;const auto &t=h->awdlListenerContextTrace.state.ticket;
        if(!e.blocked())return true;
        if(!e.same(t))return false;
        // Finite RX and TX may end naturally; cancellation need not produce a new END.
        if(waitResidency(false))return true;
        const bool removed=e.beginRemove(t,reinterpret_cast<uintptr_t>(current_thread())) && sendResidency(true);
        if(waitResidency(false))return true;
        if(!removed || itlSharedManagementTx || !queueIdle() || !stationCurrent() ||
           !h->awdlSharedMacResources.current(t,ledger(),generation(),dmaEpoch()) || !e.same(t) ||
           !h->iwm_nic_lock(&h->com))return false;
        const auto gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
        return e.retireCancelledBulkStart(gp2,itlAwdlRocNowNs());
    }
    ItlP2p::SharedReply applyPower(){
        auto &p=h->awdlListenerContextTrace.power;const auto &t=h->awdlListenerContextTrace.state.ticket;
        if(!p.acquire(t))return ItlP2p::SharedReply::Unknown;
        iwm_device_power_cmd c={};const auto reply=send(IWM_POWER_TABLE_CMD,&c,sizeof(c));p.applied(t,reply);return reply;
    }
    uint16_t devicePolicy(){return h->com.sc_ic.ic_opmode==IEEE80211_M_MONITOR?0:IWM_DEVICE_POWER_FLAGS_POWER_SAVE_ENA_MSK;}
    ItlP2p::SharedReply restorePower(const ItlP2p::SharedMacResources::Ticket &t){
        using ItlP2p::SharedReply;auto &p=h->awdlListenerContextTrace.power;
        if(!p.held())return SharedReply::Accepted;
        // Called only after station/queue, binding, MAC and exact PHY retirement.
        if(!noDataResources(t))return SharedReply::Unknown;
        for(unsigned retry=0;retry<3;++retry){
            const auto policy=devicePolicy();if(!p.beginRestore(t,policy))return SharedReply::Unknown;
            iwm_device_power_cmd c={};c.flags=htole16(policy);
            const auto reply=send(IWM_POWER_TABLE_CMD,&c,sizeof(c));
            const auto result=p.restored(t,reply,devicePolicy());
            if(result!=SharedReply::NotSubmitted || reply!=SharedReply::Accepted)return result;
        }
        return SharedReply::NotSubmitted;
    }
    ItlP2p::SharedReply queueCommand(bool enable){
        auto c=ItlP2p::listenerQueueCommand(enable,h->awdlListenerContextTrace.state.ticket.role);if(enable)c.ssn=htole16(uint16_t(h->com.txq[2].cur));return send(IWM_SCD_QUEUE_CFG,&c,sizeof(c));
    }
    size_t bindingBytes(){return isset(h->com.sc_enabled_capa,IWM_UCODE_TLV_CAPA_BINDING_CDB_SUPPORT)?
        sizeof(iwm_binding_cmd):sizeof(iwm_binding_cmd_v1);}
    void staSnapshot(uint32_t out[6]) {
        auto &ic=h->com.sc_ic;out[0]=ic.ic_state;out[1]=h->com.ns_nstate;
        out[2]=ic.ic_if.if_flags;out[3]=h->com.sc_flags;
        out[4]=ic.ic_bss?ic.ic_bss->ni_associd:0;out[5]=ic.ic_bss?ic.ic_bss->ni_port_valid:0;
    }
    ItlP2p::SharedReply send(uint32_t id,const void *wire,size_t length,uint32_t *stationStatus=nullptr) {
        using namespace ItlP2p;auto &trace=h->awdlListenerContextTrace;
        if((id!=IWM_LQ_CMD && id!=IWM_POWER_TABLE_CMD && id!=IWM_MAC_CONTEXT_CMD && id!=IWM_BINDING_CONTEXT_CMD && id!=IWM_PHY_CONTEXT_CMD && id!=IWM_ADD_STA && id!=IWM_REMOVE_STA && id!=IWM_SCD_QUEUE_CFG) || !inGate() || h->dmaDetaching || (!h->getController() || h->getController()->isInactive()) || trace.active!=Invalid || length>sizeof(iwm_mac_ctx_cmd))
            return SharedReply::NotSubmitted;
        SharedMacResources::CommandScope scope(h->awdlSharedMacResources,trace.state.ticket,
            ledger(),generation(),dmaEpoch(),reinterpret_cast<uintptr_t>(current_thread()));
        if(!scope)return SharedReply::Unknown;
        const unsigned index=trace.appendCommand();
        if(index==Invalid)return SharedReply::NotSubmitted;
        auto &r=trace.commands[index];
        r.command=id;r.length=uint32_t(length);memcpy(r.payload,wire,length);
        r.generationBefore=generation();r.dmaBefore=dmaEpoch();r.startedNs=itlAwdlRocNowNs();
        r.before=h->awdlCoexistResources.snapshot();staSnapshot(r.staBefore);
        const bool queue=id==IWM_SCD_QUEUE_CFG;
        const bool power=id==IWM_POWER_TABLE_CMD;
        const bool quality=id==IWM_LQ_CMD;
        const bool station=id==IWM_ADD_STA || id==IWM_REMOVE_STA;
        ResourceCommand expected;uint32_t detail;
        if(!station && !queue && !power && !quality && !decodeResourceWire(id,wire,length,expected,detail)){trace.active=Invalid;return SharedReply::Unknown;}
        const auto fact=(station || queue || power)?nullptr:ledger().get(expected.kind,expected.context&255);const uint64_t revision=fact?fact->revision:UINT64_MAX;
        iwm_host_cmd cmd={};cmd.id=id;cmd.data[0]=wire;cmd.len[0]=uint16_t(length);
        cmd.flags=(id==IWM_BINDING_CONTEXT_CMD || id==IWM_ADD_STA)?IWM_CMD_WANT_RESP:0;
        if(cmd.flags&IWM_CMD_WANT_RESP)cmd.resp_pkt_len=sizeof(iwm_rx_packet)+sizeof(iwm_cmd_response);
        r.flags=cmd.flags;
        h->awdlListenerContextPublish();
        int error=0;
        const bool peerQueue=queue && (static_cast<const iwm_scd_txq_cfg_cmd*>(wire)->scd_queue==IWM_AWDL_PEER_QUEUE || static_cast<const iwm_scd_txq_cfg_cmd*>(wire)->scd_queue==IWM_AWDL_AGG_QUEUE);
        const bool peerStation=(id==IWM_ADD_STA && static_cast<const iwm_add_sta_cmd*>(wire)->sta_id==IWM_AWDL_PEER_STA) ||
            (id==IWM_REMOVE_STA && static_cast<const iwm_rm_sta_cmd*>(wire)->sta_id==IWM_AWDL_PEER_STA);
        if(peerQueue){
            // DQA programs the scheduler from SCD_QUEUE_CFG. Align the host write pointer first.
            const auto &q=*static_cast<const iwm_scd_txq_cfg_cmd*>(wire);
            auto &ring=h->com.txq[q.scd_queue];
            if(!h->awdlListenerStationCommandAllowed(&cmd) || ring.queued || ring.cur!=ring.tail)error=EBUSY;
            else{
                if(q.enable){
                    if(!h->iwm_nic_lock(&h->com))error=EBUSY;
                    else{
                        error=h->iwm_enable_txq(&h->com,q.sta_id,q.scd_queue,q.tx_fifo,le16toh(q.ssn),q.tid,q.aggregate);
                        h->iwm_nic_unlock(&h->com);
                    }
                }else error=h->iwm_send_cmd(&h->com,&cmd);
            }
        } else if(queue){const auto &q=*static_cast<const iwm_scd_txq_cfg_cmd*>(wire);
            if(q.enable){
                if(!h->iwm_nic_lock(&h->com))error=EBUSY;
                else {error=h->iwm_enable_txq(&h->com,2,2,q.tx_fifo,le16toh(q.ssn),8,0);h->iwm_nic_unlock(&h->com);}
            } else if(!h->awdlListenerStation.beginQueue(trace.state.ticket))error=EBUSY;
            else error=h->iwm_send_cmd(&h->com,&cmd);
        } else error=h->iwm_send_cmd(&h->com,&cmd);
        r.nativeError=uint32_t(error);
        if(cmd.resp_pkt) {
            r.responseLength=uint32_t(cmd.resp_pkt_len);r.responseCopied=uint32_t(MIN(cmd.resp_pkt_len,sizeof(r.response)));
            memcpy(r.response,cmd.resp_pkt,r.responseCopied);h->iwm_free_resp(&h->com,&cmd);
        }
        r.generationAfter=generation();r.dmaAfter=dmaEpoch();r.finishedNs=itlAwdlRocNowNs();
        r.after=h->awdlCoexistResources.snapshot();staSnapshot(r.staAfter);trace.active=Invalid;
        if(power || quality){
            const bool same=h->awdlSharedMacResources.current(trace.state.ticket,ledger(),generation(),dmaEpoch());
            const bool valid=same && (power?listenerPowerReply(r,trace.state.ticket):
                listenerSimpleReply(r,trace.state.ticket,IWM_LQ_CMD,sizeof(iwm_lq_cmd)));
            const bool notSubmitted=same && r.slot==Invalid && r.responseCount==0;
            r.proof=uint32_t(valid?Completion::FirmwareAck:Completion::Ambiguous);
            h->awdlListenerContextPublish();
            return valid?SharedReply::Accepted:notSubmitted?SharedReply::NotSubmitted:SharedReply::Unknown;
        }
        if(queue){
            const bool valid=h->awdlSharedMacResources.current(trace.state.ticket,ledger(),generation(),dmaEpoch()) &&
                listenerQueueReply(r,trace.state.ticket);
            const bool enable=static_cast<const iwm_scd_txq_cfg_cmd*>(wire)->enable!=0;
            if(!peerQueue && (r.slot!=Invalid || h->awdlListenerStation.queueEvidence()==1))
                h->awdlListenerStation.finishQueue(trace.state.ticket,enable,valid);
            r.proof=uint32_t(valid?Completion::FirmwareAck:Completion::Ambiguous);
            h->awdlListenerContextPublish();
            return valid?SharedReply::Accepted:(r.slot==Invalid && (peerQueue || h->awdlListenerStation.queueEvidence()==0))?
                SharedReply::NotSubmitted:SharedReply::Unknown;
        }
        if(station) {
            const bool same=r.generationBefore==r.generationAfter && r.dmaBefore==r.dmaAfter &&
                h->awdlSharedMacResources.current(trace.state.ticket,ledger(),generation(),dmaEpoch());
            const bool add=id==IWM_ADD_STA;
            const bool valid=same && listenerStationReply(r,trace.state.ticket,add);
            if(valid && add && stationStatus){
                const auto packet=reinterpret_cast<const iwm_rx_packet*>(r.response);
                *stationStatus=ItlP2p::ListenerTimeEvent::read(packet->data);
            }
            const bool refused=peerStation && add && same &&
                (listenerStationReply(r,trace.state.ticket,true,IWM_ADD_STA_STATIONS_OVERLOAD) ||
                 listenerStationReply(r,trace.state.ticket,true,IWM_ADD_STA_IMMEDIATE_BA_FAILURE));
            const bool notSubmitted=same && r.slot==Invalid && r.responseCount==0;
            if(!peerStation && !notSubmitted)h->awdlListenerStation.completed(trace.state.ticket,add,valid);
            r.proof=uint32_t(valid?(add?Completion::StatusAccepted:Completion::FirmwareAck):Completion::Ambiguous);
            h->awdlListenerContextPublish();
            return valid?SharedReply::Accepted:(notSubmitted || refused)?SharedReply::NotSubmitted:SharedReply::Unknown;
        }
        const auto after=ledger().get(expected.kind,expected.context&255);
        if(expected.kind==ResourceKind::Phy && !error && after && after->revision>revision)
            h->awdlSharedMacResources.acceptPhyCompletion(trace.state.ticket,ledger(),generation(),dmaEpoch(),
                expected,reinterpret_cast<uintptr_t>(current_thread()));
        const bool same=r.generationBefore==r.generationAfter && r.dmaBefore==r.dmaAfter &&
            h->awdlSharedMacResources.current(trace.state.ticket,ledger(),generation(),dmaEpoch());
        SharedReply result=SharedReply::Unknown;
        if(same && after && !after->pending && !after->quarantined && after->revision>revision &&
           after->command.context==expected.context && after->command.action==expected.action &&
           after->presence==(expected.action==3?Presence::Absent:Presence::Present) &&
           (expected.kind==ResourceKind::Binding?after->proof==Completion::StatusAccepted:authoritativeMacCompletion(after->proof)) && !error)
            result=SharedReply::Accepted;
        else if(same && after && after->revision==revision &&
                r.before.v[CoexistenceSnapshot::Submitted]==r.after.v[CoexistenceSnapshot::Submitted])
            result=SharedReply::NotSubmitted;
        r.proof=after?uint32_t(after->proof):uint32_t(Completion::Ambiguous);
        h->awdlListenerContextPublish();return result;
    }
    ItlP2p::SharedReply mac(const iwm_mac_ctx_cmd &cmd){return send(IWM_MAC_CONTEXT_CMD,&cmd,sizeof(cmd));}
    ItlP2p::SharedReply binding(const iwm_binding_cmd &cmd,size_t n){return send(IWM_BINDING_CONTEXT_CMD,&cmd,n);}
};
#include "SharedNativeTrialRuntime.hpp"
void ItlIwm::awdlListenerContextPublish() {
    auto c=getController();if(!c)return;auto &t=awdlListenerContextTrace;
    auto d=OSDictionary::withCapacity(12);auto rows=OSArray::withCapacity(ItlP2p::ListenerCommandCapacity);
    if(!d || !rows){if(d)d->release();if(rows)rows->release();return;}
    auto number=[](OSDictionary *v,const char *key,uint64_t value){auto n=OSNumber::withNumber(value,64);if(n){v->setObject(key,n);n->release();}};
    number(d,"Version",2);number(d,"Attempt",t.state.attempt);number(d,"Result",uint32_t(t.state.result));
    number(d,"Busy",t.state.busy);number(d,"Commands",t.count);number(d,"StaBefore",t.staBefore);
    number(d,"StaAfter",t.staAfter);number(d,"Channel",t.channel);
    number(d,"Mac",t.state.ticket.mac);number(d,"Tsf",t.state.ticket.tsf);number(d,"Binding",t.state.ticket.binding);
    number(d,"PhyWireBytes",t.phyBytes);number(d,"UltraHbLayout",t.ultraHb);
    number(d,"Action",t.action);number(d,"AdmissionReasons",t.admissionReasons);
    number(d,"Beacon149Generation",awdl149BeaconGeneration);
    number(d,"Beacon149Dma",awdl149BeaconDma);
    number(d,"Beacon149Chub",awdl149BeaconChub);
    number(d,"Phy",t.state.ticket.phy);number(d,"HomePhy",t.state.ticket.homePhy);
    number(d,"Separate",t.state.ticket.separate);number(d,"SeparateQualified",t.separateQualified);
    number(d,"QualifiedGeneration",t.qualifiedGeneration);number(d,"QualifiedDma",t.qualifiedDma);
    for(unsigned phase=0;phase<2;++phase){auto fields=OSArray::withCapacity(6);if(fields){
        for(unsigned j=0;j<6;++j){auto n=OSNumber::withNumber(phase?t.staFieldsAfter[j]:t.staFieldsBefore[j],32);
            if(n){fields->setObject(n);n->release();}}
        d->setObject(phase?"StaFieldsAfter":"StaFieldsBefore",fields);fields->release();}}
    number(d,"QueueEvidence",awdlListenerStation.queueEvidence());
    number(d,"StationProof",uint32_t(awdlListenerStation.evidence()));
    number(d,"StationCommandBytes",isset(com.sc_ucode_api,IWM_UCODE_TLV_API_STA_TYPE)?sizeof(struct iwm_add_sta_cmd):sizeof(iwm_add_sta_cmd_v7));
    number(d,"PeerQueueDma",com.txq[IWM_AWDL_PEER_QUEUE].desc && com.txq[IWM_AWDL_PEER_QUEUE].cmd);
    number(d,"StationLease",awdlListenerStation.blocks(t.state.ticket));
    number(d,"PowerLease",t.power.held());number(d,"PowerState",t.power.status());number(d,"PowerDeferred",t.power.deferred);
    number(d,"StationPristine",awdlListenerStation.pristine(uint32_t(com.sc_generation),dmaEpoch));
    for(unsigned phase=0;phase<2;++phase){auto q=OSDictionary::withCapacity(6);if(!q)continue;
        const char *names[]={"Queued","Cur","Read","Tail","DirtySlots","StorageReady"};
        for(unsigned j=0;j<6;++j)number(q,names[j],phase?t.queueAfter[j]:t.queueBefore[j]);
        d->setObject(phase?"Queue2After":"Queue2Before",q);q->release();}
    number(d,"TrialChannel",t.action>=9?((t.management.submittedNs)?t.management.channel:0):0);
    auto permission=OSDictionary::withCapacity(16);
    if(permission){const auto &q=t.permission;
        const char *keys[]={"Attempted","Verified","Error","Generation","Dma","Queue","Slot","Replies","StartedNs","FinishedNs","ChubBefore","ChubAfter","Version3"};
        const uint64_t vals[]={q.attempted,q.verified,q.error,q.generation,q.dma,q.queue,q.slot,q.replies,q.startedNs,q.finishedNs,q.chubBefore,q.chubAfter,q.version3};
        for(unsigned j=0;j<13;++j)number(permission,keys[j],vals[j]);
        const void *raw[]={q.request,q.response};const unsigned bytes[]={q.requestBytes,q.responseBytes};const char *names[]={"Request","Response"};
        for(unsigned j=0;j<2;++j){auto data=OSData::withBytes(raw[j],bytes[j]);if(data){permission->setObject(names[j],data);data->release();}}
        d->setObject("PermissionQuery",permission);permission->release();
    }
    auto tx=OSDictionary::withCapacity(16);
    if(tx){const auto &m=t.management;number(tx,"FrameBytes",m.frameBytes);number(tx,"FrameControl",m.frameControl);
        number(tx,"DataAttempted",t.dataAttempted);number(tx,"DataPassed",t.dataPassed);
        if(t.action==13 || t.action==14){auto wire=OSData::withBytes(t.dataWire,sizeof(t.dataWire));if(wire){tx->setObject("DataWire",wire);wire->release();}}
        const char *keys[]={"Phase","Pending","Generation","Dma","Serial","Slot","SubmittedNs","CompletedNs","Status","Error","Replies","Reclaimed","StopReclaimed"};
        const uint64_t values[]={uint32_t(m.owner.phase),m.owner.pending,m.owner.generation,m.dma,m.serial,m.owner.index,m.submittedNs,m.completedNs,m.status,m.error,m.replies,m.reclaimed,m.stopReclaimed};
        for(unsigned j=0;j<13;++j)number(tx,keys[j],values[j]);
        auto raw=OSData::withBytes(m.response,MIN(m.responseBytes,sizeof(m.response)));if(raw){tx->setObject("Response",raw);raw->release();}
        auto observed=OSDictionary::withCapacity(14);
        if(observed){
            const char *names[]={"RxSeen","LaneSeen","LaneRejected","LastRxNs","LastLaneNs","LastRxQueue","LastRxSlot","LastLaneGeneration","LastLaneDma","FirstLaneBytes","LastLaneBytes"};
            const uint64_t vals[]={m.rxSeen,m.laneSeen,m.laneRejected,m.lastRxNs,m.lastLaneNs,m.lastRxQueue,m.lastRxSlot,m.lastLaneGeneration,m.lastLaneDma,m.firstLaneBytes,m.lastLaneBytes};
            for(unsigned j=0;j<11;++j)number(observed,names[j],vals[j]);
            const void *data[]={m.firstLane,m.lastLane};const size_t lengths[]={MIN(m.firstLaneBytes,sizeof(m.firstLane)),MIN(m.lastLaneBytes,sizeof(m.lastLane))};
            const char *rawNames[]={"FirstLane","LastLane"};
            for(unsigned j=0;j<2;++j){auto raw=OSData::withBytes(data[j],lengths[j]);if(raw){observed->setObject(rawNames[j],raw);raw->release();}}
            tx->setObject("ObservedResponses",observed);observed->release();
        }
        number(tx,"ResidencyUid",m.residencyUid);number(tx,"ResidencyFragment",m.residencyFragment);number(tx,"ResidencyRevoked",m.residencyRevoked);number(tx,"ResidencyCompletion",m.residencyCompletion);number(tx,"ResidencyWitnessGp2",m.residencyWitnessGp2);number(tx,"ResidencyWitnessNs",m.residencyWitnessNs);
        number(tx,"ResidencyEventScope",m.residencyEventScope);number(tx,"ResidencyReceiveRequired",m.residencyReceiveRequired);number(tx,"FreshDeadlineNs",m.freshDeadlineNs);number(tx,"ValidAntenna",m.validAntenna);number(tx,"NonSharedAntenna",m.nonSharedAntenna);
        number(tx,"SelectedAntenna",m.selectedAntenna);number(tx,"AntennaPolicy",m.antennaPolicy);number(tx,"FlushSubmittedNs",m.flushSubmittedNs);
        number(tx,"TxRxCount",m.txRxCount);number(tx,"TxRxChannel",m.txRxChannel);number(tx,"TxRxIndex",m.txRxIndex);
        number(tx,"TxRxGp2",m.txRxGp2);number(tx,"TxRxFirstNs",m.txRxFirstNs);number(tx,"TxRxLastNs",m.txRxLastNs);number(tx,"BtNotificationBytes",m.btBytes);number(tx,"BtNotificationNs",m.btNs);
        auto bt=OSData::withBytes(m.btRaw,MIN(m.btBytes,sizeof(m.btRaw)));if(bt){tx->setObject("BtNotificationRaw",bt);bt->release();}
        auto scheduler=OSArray::withCapacity(4);
        if(scheduler){for(unsigned phase=0;phase<4;++phase){
            const auto &s=m.scheduler[phase];auto row=OSDictionary::withCapacity(15);if(!row)continue;
            const char *names[]={"Phase","Result","AtNs","GenerationBefore","GenerationAfter","DmaBefore","DmaAfter","WritePointerRaw","ReadPointerRaw","QueueStatusRaw","EnableControlRaw","ActiveRaw","DescriptorBaseMatches","HostCur","HostTail","HostQueued"};
            const uint64_t vals[]={phase,s.result,s.atNs,s.generationBefore,s.generationAfter,s.dmaBefore,s.dmaAfter,s.writePointer,s.readPointer,s.queueStatus,s.enableControl,s.active,s.descriptorBaseMatches,s.hostCur,s.hostTail,s.hostQueued};
            for(unsigned j=0;j<16;++j)number(row,names[j],vals[j]);
            number(row,"Gp2",s.gp2);number(row,"TxFactRaw",s.txfact);number(row,"GpControlRaw",s.gpControl);
            number(row,"FhConfigRaw",s.fhConfig);number(row,"FhCreditRaw",s.fhCredit);number(row,"FhErrorRaw",s.fhError);
            number(row,"MemoryError",s.memoryError);number(row,"RatidWordRaw",s.ratidWord);number(row,"FlowStatusRaw",s.flowStatus);
            const void *raw[]={s.context,s.txStatus,s.flowTrb};const unsigned bytes[]={sizeof(s.context),sizeof(s.txStatus),sizeof(s.flowTrb)};
            const char *keys[]={"ContextRaw","TxStatusRaw","FlowTrbRaw"};
            for(unsigned j=0;j<3;++j){auto data=OSData::withBytes(raw[j],bytes[j]);if(data){row->setObject(keys[j],data);data->release();}}
            scheduler->setObject(row);row->release();
        }tx->setObject("SchedulerSamples",scheduler);scheduler->release();}
        d->setObject("ManagementTx",tx);tx->release();
    }
    auto publishWitness=[&](OSDictionary *parent,const ItlP2p::SharedControlSession::ReceiveWitness &r){
        auto item=OSDictionary::withCapacity(6);if(!item)return;
        number(item,"Bytes",r.bytes);number(item,"Gp2",r.gp2);number(item,"AtNs",r.atNs);
        number(item,"Uid",r.uid);number(item,"Fragment",r.fragment);
        auto raw=OSData::withBytes(r.wire,r.bytes);if(raw){item->setObject("Wire",raw);raw->release();}
        parent->setObject("ReceiveWitness",item);item->release();
    };
    auto control=OSDictionary::withCapacity(12);auto controlFrames=OSArray::withCapacity(ItlP2p::SharedControlSession::Capacity);
    if(control && controlFrames){const auto &s=t.control;
        publishWitness(control,s.submittedWitness);number(control,"SyncTimingQualified",0);
        number(control,"PhaseDeferrals",s.phaseDeferrals);number(control,"DeferredUid",s.deferredUid);
        number(control,"DeferredFragment",s.deferredFragment);number(control,"DeferredFrame",s.deferredFrame);
        unsigned refused=0,recoveredRefused=0;
        for(unsigned i=0;i<t.residency.count;++i){const auto &event=t.residency.events[i];
            if(ItlP2p::ListenerTimeEvent::read(event.add+8)==9 && !event.starts && event.startWaitReason==5)++refused;
            if(event.recovered==2)++recoveredRefused;}
        number(control,"StartRefusals",refused);number(control,"RecoveredStartRefusals",recoveredRefused);
        number(control,"QualificationStage",s.qualificationStage);number(control,"QualificationDeferrals",s.qualificationDeferrals);number(control,"QualificationRefusals",s.qualificationRefusals);
        number(control,"StopReason",s.stopReason);number(control,"WarmupPassed",s.warmupDone);
        auto warmup=OSDictionary::withCapacity(12);
        if(warmup){const auto &w=s.warmup;
            number(warmup,"Bytes",w.bytes);number(warmup,"Status",w.status);number(warmup,"Error",w.error);number(warmup,"Slot",w.slot);
            number(warmup,"PreparedNs",w.preparedNs);number(warmup,"SubmittedNs",w.submittedNs);number(warmup,"CompletedNs",w.completedNs);
            number(warmup,"ResidencyEventScope",s.warmupEventScope);number(warmup,"TimeEventUid",s.warmupUid);number(warmup,"ResidencyFragment",w.submissionFragment);number(warmup,"ResidencyReceiveRequired",w.receiveRequired);
            publishWitness(warmup,w.witness);
            const void *raw[]={w.wire,w.response};const unsigned bytes[]={w.bytes,w.responseBytes};const char *names[]={"Frame","Response"};
            for(unsigned i=0;i<2;++i){auto data=OSData::withBytes(raw[i],bytes[i]);if(data){warmup->setObject(names[i],data);data->release();}}
            control->setObject("WarmupProbe",warmup);warmup->release();
        }
        number(control,"Active",s.active);number(control,"Generation",s.generation);number(control,"Dma",s.dma);
        number(control,"HomeMifAccepted",s.homeMifAccepted);number(control,"RocMifAccepted",s.rocMifAccepted);number(control,"MifRejected",s.mifRejected);number(control,"LastBuildFailure",s.lastBuildFailure);
        const char *mifNames[]={"HomeMif","RocMif","RejectedMif"};
        for(unsigned i=0;i<3;++i){const auto &r=s.mifReceipts[i];auto item=OSDictionary::withCapacity(10);if(!item)continue;
            number(item,"Bytes",r.bytes);number(item,"Copied",r.copied);number(item,"Lane",r.lane);number(item,"Reason",r.reason);
            number(item,"Channel",r.channel);number(item,"MacPhyIndex",r.index);number(item,"Gp2",r.gp2);number(item,"AtNs",r.atNs);
            auto raw=OSData::withBytes(r.wire,r.copied);if(raw){item->setObject("Wire",raw);raw->release();}
            control->setObject(mifNames[i],item);item->release();}
        number(control,"EndNs",s.endNs);number(control,"Observed",s.observed);number(control,"Frames",s.count);
        number(control,"Reason",s.reason);number(control,"Completed",s.schedule.completed);number(control,"Psf",s.schedule.psf);number(control,"Mif",s.schedule.mif);
        for(unsigned j=0;j<s.count && j<ItlP2p::SharedControlSession::Capacity;++j){const auto &f=s.frames[j];auto row=OSDictionary::withCapacity(10);if(!row)continue;
            number(row,"Kind",f.kind);number(row,"Status",f.status);number(row,"Error",f.error);number(row,"Slot",f.slot);
            number(row,"PreparedNs",f.preparedNs);number(row,"SubmittedNs",f.submittedNs);number(row,"CompletedNs",f.completedNs);number(row,"SourceAgeUs",f.sourceAgeUs);
            number(row,"TimeEventUid",t.residency.frameUid[j]);publishWitness(row,f.witness);
            number(row,"ResidencyEventScope",f.eventScope);number(row,"ResidencyFragment",f.submissionFragment);number(row,"ResidencyReceiveRequired",f.receiveRequired);number(row,"DeferredUid",f.deferredUid);number(row,"DeferredFragment",f.deferredFragment);
            auto sync=OSData::withBytes(f.syncSource,6);if(sync){row->setObject("SyncSource",sync);sync->release();}
            const void *data[]={f.wire,f.response};const unsigned bytes[]={f.bytes,f.responseBytes};const char *names[]={"Frame","Response"};
            for(unsigned k=0;k<2;++k){auto raw=OSData::withBytes(data[k],bytes[k]);if(raw){row->setObject(names[k],raw);raw->release();}}
            controlFrames->setObject(row);row->release();}
        control->setObject("Records",controlFrames);d->setObject("ControlSession",control);
    }
    if(control)control->release();if(controlFrames)controlFrames->release();
    number(d,"ProtectedResources",awdlSharedMacResources.protectedResources());
    number(d,"TimeEventLease",t.residency.blocked());
    auto eventState=OSDictionary::withCapacity(8);auto eventRows=OSArray::withCapacity(ItlP2p::ListenerTimeEvent::Capacity);
    if(eventState && eventRows){
        const auto &lease=t.residency;
        number(eventState,"Generation",lease.ticket.generation);number(eventState,"Dma",lease.ticket.dmaEpoch);
        number(eventState,"Owner",lease.ticket.serial);number(eventState,"Mac",lease.ticket.mac);
        number(eventState,"Count",lease.count);number(eventState,"PhysicalStops",lease.physicalStops);
        number(eventState,"Capacity",lease.Capacity);number(eventState,"TransmitLimit",lease.transmitLimit());number(eventState,"NativeData",lease.nativeData);
        number(eventState,"HistoryDropped",lease.historyDropped);number(eventState,"RetiredThroughGp2",lease.retiredThroughGp2);number(eventState,"RetiredThroughNs",lease.retiredThroughNs);
        number(eventState,"DurationTu",ItlP2p::ListenerTimeEvent::DurationTu);number(eventState,"GuardUs",ItlP2p::ListenerTimeEvent::GuardUs);
        for(unsigned i=0;i<lease.count;++i){
            const auto &e=lease.events[i];auto item=OSDictionary::withCapacity(16);if(!item)continue;
            number(item,"Uid",e.uid);number(item,"Phase",e.phase);number(item,"StartGp2",e.startGp2);number(item,"EndGp2",e.endGp2);
            number(item,"Starts",e.starts);number(item,"Ends",e.ends);number(item,"Failures",e.failures);number(item,"Ignored",e.ignored);
            number(item,"Type",ItlP2p::ListenerTimeEvent::read(e.add+8));number(item,"DurationTu",ItlP2p::ListenerTimeEvent::read(e.add+28));number(item,"EndWhilePending",e.endWhilePending);number(item,"FlushAttempted",e.flushAttempted);
            number(item,"QueueAtStart",e.startDepth);number(item,"QueueAtEnd",e.endDepth);
            number(item,"DataSubmitted",e.dataSubmissions);number(item,"DataBusyNs",e.dataBusyNs);
            if(e.uploadChecked){
                item->setObject("UploadPeerPresent",e.uploadPeerPresent?kOSBooleanTrue:kOSBooleanFalse);
                item->setObject("UploadCommonOpen",e.uploadCommonOpen?kOSBooleanTrue:kOSBooleanFalse);
                if(e.uploadBlock)number(item,"UploadBlock",e.uploadBlock);
                if(e.uploadSubmitError)number(item,"UploadSubmitError",e.uploadSubmitError);
            }
            number(item,"DataAckBytes",e.dataAckBytes);number(item,"DataPending",e.pendingData);
            number(item,"StartWaitReason",e.startWaitReason);number(item,"StartWaitStationReasons",e.startWaitStation);
            number(item,"StartWaitSleepResult",e.startWaitSleep);number(item,"StartWaitPhase",e.startWaitPhase);number(item,"StartWaitNs",e.startWaitNs);
            number(item,"RequestedNs",e.requestedNs);number(item,"StartNs",e.startNs);number(item,"EndNs",e.endNs);
            number(item,"RequestGp2",e.requestGp2);number(item,"RequestClockKnown",e.requestClockKnown);
            number(item,"AdmissionStage",e.admissionStage);number(item,"AdmissionGp2",e.admissionGp2);
            number(item,"AdmissionBeforeNs",e.admissionBeforeNs);number(item,"AdmissionAfterNs",e.admissionAfterNs);
            number(item,"ReceiveWitnesses",e.witnesses);number(item,"WitnessGp2",e.witnessGp2);number(item,"WitnessNs",e.witnessNs);
            number(item,"PlanGp2",e.planGp2);number(item,"PlanSyncGp2",e.planSyncGp2);number(item,"PlanStreak",e.planStreak);number(item,"PlanDelayUs",e.planDelayUs);
            number(item,"TotalReceiveWitnesses",e.totalWitnesses);number(item,"FragmentSerial",e.fragmentSerial);number(item,"FragmentOpen",e.fragmentOpen);number(item,"FragmentFaults",e.fragmentFaults);number(item,"NotificationDropped",e.notificationDropped);
            number(item,"FragmentStartGp2",e.fragmentStartGp2);number(item,"FragmentEndGp2",e.fragmentEndGp2);number(item,"FragmentStartNs",e.fragmentStartNs);number(item,"FragmentEndNs",e.fragmentEndNs);
            number(item,"UnexpectedFragments",e.unexpectedFragments);number(item,"FlushReason",e.flushReason);
            number(item,"BuildFailure",e.buildFailure);number(item,"RecoveredWithoutSubmission",e.recovered!=0);number(item,"RecoveryReason",e.recovered);
            for(unsigned kind=0;kind<3;++kind){
                const auto &receipt=kind==2?e.flushReceipt:kind==1?e.removeReceipt:e.addReceipt;auto command=OSDictionary::withCapacity(8);if(!command)continue;
                number(command,"Queue",receipt.queue);number(command,"Slot",receipt.slot);number(command,"Replies",receipt.replies);
                number(command,"Error",receipt.error);number(command,"ResponseBytes",receipt.bytes);
                auto payload=OSData::withBytes(kind==2?e.flush:kind==1?e.remove:e.add,kind==2?8:36);auto response=OSData::withBytes(receipt.packet,MIN(receipt.bytes,24u));
                if(payload){command->setObject("Payload",payload);payload->release();}
                if(response){command->setObject("Response",response);response->release();}
                item->setObject(kind==2?"Flush":kind==1?"Remove":"Add",command);command->release();
            }
            auto notifications=OSArray::withCapacity(ItlP2p::ListenerTimeEvent::NotificationCapacity);
            if(notifications){for(unsigned k=0;k<e.notificationCount;++k){
                auto row=OSDictionary::withCapacity(2);if(!row)continue;number(row,"ReceivedNs",e.notificationNs[k]);
                auto wire=OSData::withBytes(e.notifications[k],24);if(wire){row->setObject("Wire",wire);wire->release();}
                notifications->setObject(row);row->release();
            }item->setObject("Notifications",notifications);notifications->release();}
            eventRows->setObject(item);item->release();
        }
        eventState->setObject("Records",eventRows);d->setObject("Residency",eventState);
    }
    if(eventRows)eventRows->release();if(eventState)eventState->release();
    for(unsigned i=0;i<t.count && i<ItlP2p::ListenerCommandCapacity;++i) {
        const auto &r=t.commands[i];auto row=OSDictionary::withCapacity(20);if(!row)continue;
        const char *keys[]={"Command","Length","Flags","NativeError","Proof","Queue","Slot","ResponseLength","ResponseCopied",
            "StartedNs","FinishedNs","DmaBefore","DmaAfter","GenerationBefore","GenerationAfter"};
        const uint64_t vals[]={r.command,r.length,r.flags,r.nativeError,r.proof,r.queue,r.slot,r.responseLength,r.responseCopied,
            r.startedNs,r.finishedNs,r.dmaBefore,r.dmaAfter,r.generationBefore,r.generationAfter};
        for(unsigned j=0;j<15;++j)number(row,keys[j],vals[j]);
        number(row,"ResponseCount",r.responseCount);
        auto payload=OSData::withBytes(r.payload,r.length);if(payload){row->setObject("Payload",payload);payload->release();}
        auto response=OSData::withBytes(r.response,r.responseCopied);if(response){row->setObject("Response",response);response->release();}
        const char *staKeys[]={"StaState","StaNextState","IfFlags","DriverFlags","AssocId","PortValid"};
        for(unsigned k=0;k<2;++k) {
            auto sta=OSDictionary::withCapacity(6);
            if(sta){for(unsigned j=0;j<6;++j)number(sta,staKeys[j],k?r.staAfter[j]:r.staBefore[j]);
                row->setObject(k?"StaAfter":"StaBefore",sta);sta->release();}

            auto view=OSDictionary::withCapacity(ItlP2p::CoexistenceSnapshot::Count);if(!view)continue;
            const auto &values=k?r.after:r.before;
            for(unsigned j=0;j<ItlP2p::CoexistenceSnapshot::Count;++j)number(view,ItlP2p::CoexistenceSnapshot::name(j),values.v[j]);
            row->setObject(k?"After":"Before",view);view->release();
        }
        rows->setObject(row);row->release();
    }
    auto rx=OSDictionary::withCapacity(10);
    if(rx) {
        number(rx,"NativeContextData",awdlListenerRx.nativeDataFrames);number(rx,"NativeCandidateData",awdlListenerRx.nativeCandidateFrames);
        number(rx,"Mode",awdlListenerRx.mode);number(rx,"StartedNs",awdlListenerRx.startedNs);
        number(rx,"EndedNs",awdlListenerRx.endedNs);number(rx,"StopReason",awdlListenerRx.stopReason);
        number(rx,"Qualified",awdlListenerRx.qualified);number(rx,"FilterConfigured",awdlListenerRx.filterConfigured);
        for(unsigned phase=0;phase<2;++phase) {
            const auto &s=phase?awdlListenerRx.during:awdlListenerRx.baseline;
            auto view=OSDictionary::withCapacity(9);if(!view)continue;
            number(view,"Frames",s.frames);number(view,"Valid",s.valid);number(view,"Malformed",s.malformed);
            number(view,"BadStatus",s.badStatus);number(view,"AwdlCandidates",s.awdl);number(view,"Quarantined",s.quarantined);
            number(view,"PsfValidEnvelope",s.psf);number(view,"MifValidEnvelope",s.mif);
            const char *names[]={"MacMasks","MacPhyIndices","Channels","PsfChannels","MifChannels"};
            const uint64_t *values[]={s.masks,s.indices,s.channels,s.psfChannels,s.mifChannels};
            for(unsigned k=0;k<5;++k) {
                auto hist=OSArray::withCapacity(10);if(!hist)continue;
                for(unsigned j=0;j<256;++j)if(values[k][j]) {
                    auto item=OSDictionary::withCapacity(2);if(!item)continue;
                    number(item,"Value",j);number(item,"Count",values[k][j]);hist->setObject(item);item->release();
                }
                view->setObject(names[k],hist);hist->release();
            }
            number(view,"LastEnvelopeChannel",s.lastChannel);number(view,"LastEnvelopeIndex",s.lastIndex);
            number(view,"LastEnvelopeSubtype",s.lastSubtype);
            auto source=OSData::withBytes(s.lastSource,6);if(source){view->setObject("LastEnvelopeSource",source);source->release();}
            rx->setObject(phase?"During":"Baseline",view);view->release();
        }
        d->setObject("ReceiveObservation",rx);rx->release();
    }
    d->setObject("WireCommands",rows);rows->release();c->setProperty("AWDLListenerContextTrial",d);d->release();
}
// Called by the ordinary state worker before RUN teardown takes splnet.
void ItlIwm::awdlYieldToStationTransition() {
    getMainCommandGate()->runAction([](OSObject *,void *arg,void *,void *,void *)->IOReturn {
        auto h=static_cast<ItlIwm *>(arg);
        auto &n=h->awdlSharedNative;
        auto &trace=h->awdlListenerContextTrace;
        if(!n.active || trace.action!=14 || !trace.state.busy)return kIOReturnSuccess;
        const auto epoch=n.epoch;
        __atomic_store_n(&h->awdlHostSearchStopEpoch,epoch,__ATOMIC_SEQ_CST);
        __atomic_store_n(&h->awdlHostSearchStopPending,1,__ATOMIC_SEQ_CST);
        auto gate=h->getMainCommandGate();
        gate->commandWakeup(&trace.control,false);
        if(h->getMainWorkLoop()->onThread())return kIOReturnSuccess;
        // Use the existing native close interval. On timeout the ordinary state
        // machine retains its normal recovery path, including hardware reset.
        uint64_t deadline;clock_interval_to_deadline(2,kSecondScale,&deadline);
        while(n.epoch==epoch && trace.state.busy && h->awdlSharedMacResources.protectedResources()){
            if(gate->commandSleep(&trace.state,deadline,THREAD_UNINT)!=THREAD_AWAKENED)break;
        }
        return kIOReturnSuccess;
    },this);
}
IOReturn ItlIwm::awdlListenerContextRequest(unsigned requested) {
    if(requested<1 || requested>18)return kIOReturnBadArgument;
    const unsigned action=requested>=12?11:requested; // Same role6 resource transaction.
    const bool cleanup=action==2;
    ItlAwdlRocLifetime lifetime(this,getMainCommandGate(),getMainWorkLoop());
    ItlAwdlRocLifetime controllerLifetime(getController(),nullptr,nullptr);
    if(!getMainWorkLoop()->inGate())return getMainCommandGate()->runAction([](OSObject*,void *arg,void *requested,void*,void*)->IOReturn{
        return static_cast<ItlIwm*>(arg)->awdlListenerContextRequest(*static_cast<unsigned*>(requested));},this,&requested);
    const bool probe149=requested==17;
    if(probe149)requested=12;
    const bool native149=requested==18;
    const bool systemManaged=requested==16 || native149;
    const bool extendedNative=requested==15 || systemManaged;
    if(extendedNative)requested=14; // Both requests use the same shared transport and STA teardown.
    auto &trace=awdlListenerContextTrace;
    if(!getController() || getController()->isInactive() || dmaDetaching || getMainWorkLoop()->onThread() || trace.state.busy ||
       (!cleanup && awdlSharedMacResources.protectedResources()))return kIOReturnBusy;
    const bool unassociated=((systemManaged && !native149) || requested==5) && ItlIbssExclusiveTransport{this}.unassociatedStation();
    if(awdlScanAdmission)return kIOReturnBusy;
    struct Admission {
        bool *flag;
        ~Admission(){if(flag)*flag=false;}
    } admission{unassociated?&awdlScanAdmission:nullptr};
    if(unassociated)awdlScanAdmission=true;
    if(unassociated && (com.sc_flags&(IWM_FLAG_SCANNING|IWM_FLAG_BGSCAN))){
        const auto gen=com.sc_generation;const auto dma=dmaEpoch;
        uint64_t deadline;clock_interval_to_deadline(le16toh(IWM_SCHED_SCAN_WATCHDOG),kMillisecondScale,&deadline);
        while(com.sc_flags&(IWM_FLAG_SCANNING|IWM_FLAG_BGSCAN)){
            if(getMainCommandGate()->commandSleep(&awdlScanAdmission,deadline,THREAD_UNINT)!=THREAD_AWAKENED ||
               gen!=com.sc_generation || dma!=dmaEpoch || !ItlIbssExclusiveTransport{this}.unassociatedStation())
                return kIOReturnNotReady;
        }
        if(trace.state.busy || awdlSharedMacResources.protectedResources())return kIOReturnBusy;
    }
    if(requested==14 && !unassociated && com.ns_nstate!=IEEE80211_S_RUN)return kIOReturnNotReady;
    if(cleanup && !awdlSharedMacResources.owns(trace.state.ticket))return kIOReturnNotReady;
    if(!awdlSharedMacResources.owns(trace.state.ticket) &&
       (awdlListenerRx.generation!=uint32_t(com.sc_generation) || awdlListenerRx.dma!=dmaEpoch))
        awdlListenerRx.reset(uint32_t(com.sc_generation),dmaEpoch);
    if(trace.qualifiedGeneration!=uint32_t(com.sc_generation) || trace.qualifiedDma!=dmaEpoch)trace.separateQualified=false;
    if(action==4 && !awdlListenerRx.qualified)return kIOReturnNotReady;
    if((action==6 || action==7 || action==8 || action==9 || (action==10 || action==11)) && !trace.separateQualified)return kIOReturnNotReady;
    trace.management={};trace.permission={};trace.dataAttempted=trace.dataPassed=false;memset(trace.dataWire,0,sizeof(trace.dataWire));
    trace.count=0;trace.active=ItlP2p::Invalid;trace.action=requested;trace.admissionReasons=0;
    ItlListenerContextTransport transport(this);transport.action=action;transport.extendedNative=extendedNative;transport.systemManaged=systemManaged;transport.unassociated=unassociated;
    if(!cleanup && action>=8)awdlIbssPassiveTraceStart(); // Existing fault recorder, no RF or MMIO change.
    if(!cleanup){
        uint8_t local[6]={};transport.address(local);awdlListenerRx.prepare(action,local,requested==14);
    }
    transport.probe149=probe149;transport.native149=native149;
    transport.staSnapshot(trace.staFieldsBefore);transport.queueSnapshot(trace.queueBefore);
    trace.staBefore=transport.stationCurrent();
    trace.channel=transport.phy&&transport.phy->channel?ieee80211_chan2ieee(&com.sc_ic,transport.phy->channel):0;
    if(action>=9){
        // Selection requires an independent verified GET_CURRENT.
        if(!transport.refreshPermission()){
            trace.state.result=ItlP2p::ListenerTrialResult::NotReady;trace.admissionReasons=131072;
            transport.staSnapshot(trace.staFieldsAfter);transport.queueSnapshot(trace.queueAfter);
            trace.staAfter=transport.stationCurrent();awdlListenerContextPublish();return kIOReturnNotReady;
        }
        if(systemManaged && !native149){
            transport.preferWideDiscovery=!unassociated;
            transport.initialWide=transport.preferWideDiscovery &&
                awdlWidePhyFailedGeneration!=transport.generation() && ItlSharedManagementTx::wideAllowed(this,149);
            transport.native149=transport.initialWide;
            transport.targetChannel=transport.initialWide?149:6;
        }
        else if(!probe149 && !native149 && (((action==10 || action==11) && requested!=14) || (!transport.activeTransmitAllowed() && ItlSharedManagementTx::transmitAllowed(this,6))))transport.targetChannel=6;
    }
    ItlP2p::ListenerTrialResult result;
    if(cleanup) {
        trace.state.busy=true;trace.state.result=ItlP2p::ListenerTrialResult::Running;
        transport.retireStation();
        ItlP2p::SharedMacRetirement<ItlListenerContextTransport> retire(awdlSharedMacResources,trace.state.ticket);
        result=retire.step(transport)==ItlP2p::RetirementResult::Done?
            ItlP2p::ListenerTrialResult::Retired:ItlP2p::ListenerTrialResult::Quarantined;
        trace.state.result=result;trace.state.busy=false;
    } else result=ItlP2p::runListenerContextTrial(transport,awdlSharedMacResources,trace.state);
    if((requested==14 || cleanup) && awdlSharedNative.active && !awdlSharedMacResources.protectedResources() && !ItlSharedNativeControlBusy(getController())){
        const auto epoch=awdlSharedNative.epoch;
        awdlNativeSearch.stop(epoch,1);awdlNativeSearch.restoring(epoch,awdlSharedNative.ticket.generation);
        awdlNativeSearch.finish(epoch,true,(transport.stationReasons()&~uint32_t(64))==0,true);awdlSharedNative.retired=true;
        if(awdlNativeDiscovery.epoch==epoch){for(auto &peer:awdlNativeDiscovery.peers)peer.preparing=peer.prepared=peer.published=false;awdlNativeDiscovery.updatePeers();awdlNativeDiscoveryPublish();}
        awdlSharedNative.active=false;awdlSharedNativePublish();awdlNativeSearchPublish();
    }
    if(action==5){trace.separateQualified=result==ItlP2p::ListenerTrialResult::Passed;
        trace.qualifiedGeneration=uint32_t(com.sc_generation);trace.qualifiedDma=dmaEpoch;}
    if(action==3)awdlListenerRx.qualified=result==ItlP2p::ListenerTrialResult::Passed && awdlListenerRx.during.valid>0;
    if(!awdlSharedMacResources.protectedResources())awdlListenerRx.filterConfigured=false;
    if(itlSharedManagementTx && itlSharedManagementTx->hal==this && !itlSharedManagementTx->calls &&
       !itlSharedManagementTx->evidence.owner.pending && !itlSharedManagementTx->held){
        trace.management=itlSharedManagementTx->evidence;auto p=itlSharedManagementTx;itlSharedManagementTx=nullptr;delete p;
    }
    transport.staSnapshot(trace.staFieldsAfter);transport.queueSnapshot(trace.queueAfter);
    trace.staAfter=transport.stationCurrent();awdlListenerContextPublish();
    getMainCommandGate()->commandWakeup(&trace.state,false);
    return (result==ItlP2p::ListenerTrialResult::Passed || result==ItlP2p::ListenerTrialResult::Retired)?kIOReturnSuccess:
        result==ItlP2p::ListenerTrialResult::NotReady?kIOReturnNotReady:kIOReturnError;
}
#endif
