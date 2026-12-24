// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SingleFrameAdapter.hpp"
#include "ListenerDmaRuntime.hpp"
#include "SharedManagementTx.hpp"
#include "MccChannelProfile.hpp"
#include "Channel6Policy.hpp"
#include "SharedEndpointRuntime.hpp"
static_assert(IWM_AWDL_AGG_QUEUE==19 && IWM_AWDL_PEER_QUEUE==18 && IWM_AWDL_PEER_STA==5 && IWM_MAX_TID_COUNT==8,"API46 peer TX reply and queue mask ABI");
struct ItlNativeTxPair;
struct ItlSharedManagementTx : ItlListenerDma {
    ItlSharedEndpoint endpoint;
    Buffer buffer;ItlP2p::SharedManagementTx evidence;
    ItlP2p::SharedMacResources::Ticket ticket;
    unsigned calls=0,targetChannel=149;bool stopped=false,probe149=false,native149=false;
    ieee80211_node *bss=nullptr;uint8_t bssid[6]={};uint32_t stationMac=ItlP2p::Invalid;
    explicit ItlSharedManagementTx(ItlIwm *h):ItlListenerDma(h),endpoint((h->awdlListenerContextTrace.action==13 || h->awdlListenerContextTrace.action==14)){
        if(h->com.sc_ic.ic_bss){bss=ieee80211_ref_node(h->com.sc_ic.ic_bss);memcpy(bssid,bss->ni_bssid,6);
            const auto n=reinterpret_cast<const iwm_node*>(bss);stationMac=IWM_FW_CMD_ID_AND_COLOR(n->in_id,n->in_color);}
    }
    ItlNativeTxPair *pair=nullptr;
    uint64_t umiEpoch=0;
    uint32_t umiToken=0;
    ~ItlSharedManagementTx();
    bool stationCurrent(){
        const ItlIbssExclusiveTransport health{hal};const auto n=reinterpret_cast<const iwm_node*>(hal->com.sc_ic.ic_bss);
        if(ticket.separate && ticket.homePhy==ItlP2p::Invalid)
            return endpoint.current() && health.unassociatedStation() &&
                !(hal->com.sc_flags&(IWM_FLAG_HW_ERR|IWM_FLAG_RFKILL|IWM_FLAG_SHUTDOWN|IWM_FLAG_SCANNING|IWM_FLAG_BGSCAN|IWM_FLAG_TE_ACTIVE));
        return endpoint.current() && bss && hal->com.sc_ic.ic_bss==bss && !memcmp(bssid,bss->ni_bssid,6) &&
            IWM_FW_CMD_ID_AND_COLOR(n->in_id,n->in_color)==stationMac && n->in_phyctxt && n->in_phyctxt->id==(ticket.homePhy&255) &&
            health.administrativelyUp() && health.associatedAndAuthorized() &&
            !(hal->com.sc_flags&(IWM_FLAG_HW_ERR|IWM_FLAG_RFKILL|IWM_FLAG_SHUTDOWN|IWM_FLAG_SCANNING|IWM_FLAG_BGSCAN|IWM_FLAG_TE_ACTIVE));
    }
    static bool transmitAllowed(ItlIwm *h,unsigned targetChannel,bool probe149=false,bool native149=false,bool peerPrimary=true){
        if(!ItlAwdl::nativeOperatingClass(targetChannel))return false;
        using D=ItlIbss::ExperimentObservation;auto counters=h->awdlProbeCounters;if(!counters)return false;
        const auto &d=counters->ibss;const auto &c=h->com.sc_ic.ic_channels[targetChannel];
        ItlIbss::MccChannelProfile m;m.decoded=d.get(D::MccProfileVersion)==1 && d.get(D::MccDecoded);
        m.generation=d.get(D::MccGeneration);m.status=d.get(D::MccStatus);m.present=d.get(D::MccPresent);
        m.flags6=d.get(D::MccFlags6);m.flags149=d.get(D::MccFlags149);
        const bool dataPrimary=peerPrimary && !probe149 && h->awdlSharedNative.active &&
            h->awdlListenerContextTrace.action==14;
        if(dataPrimary || (native149 && !probe149 && targetChannel!=6)){
            const auto &trace=h->awdlListenerContextTrace;
            const auto &q=trace.permission;
            const auto generation=uint32_t(h->com.sc_generation);
            const unsigned band=targetChannel<=14?0x10080u:0x10100u;
            const unsigned mhz=targetChannel==14?2484:targetChannel<=13?2407+5*targetChannel:5000+5*targetChannel;
            if(trace.action!=14 || !generation || !m.accepted() || m.generation!=generation ||
               d.get(D::NvmChannelFlagsVersion)!=1 || c.ic_freq!=mhz || (c.ic_flags&band)!=band ||
               (c.ic_flags&0x280000u))return false;
            if(dataPrimary && !(c.ic_flags&IEEE80211_CHAN_PASSIVE) && h->awdlMccPrimary20.has(targetChannel))return true;
            if(targetChannel==6)return ItlIbss::channel6ProfileAllowed(6,c.ic_freq,c.ic_flags,d.get(D::NvmFlags6),true,m,generation);
            if(!(c.ic_flags&0x200u) && h->awdlNvmActive.has(targetChannel) && h->awdlMccActive.has(targetChannel))return true;
            if(!q.verified || q.generation!=generation || q.dma!=h->dmaEpoch ||
               q.chubBefore!=d.get(D::MccChubCount))return false;
            return targetChannel>14 && h->awdlNvmUpper.has(targetChannel) && h->awdlMccUpper.has(targetChannel);
        }
        if(targetChannel!=6 && targetChannel!=149)return false;
        if(probe149 || native149){
            const auto &trace=h->awdlListenerContextTrace;
            const auto &q=trace.permission;
            const auto generation=uint32_t(h->com.sc_generation);
            m.country=d.get(D::MccCountry);
            return targetChannel==149 && trace.action==(native149?14u:12u) && q.verified && q.generation==generation &&
                q.dma==h->dmaEpoch && q.chubBefore==d.get(D::MccChubCount) &&
                c.ic_freq==5745 && (c.ic_flags&0x10100u)==0x10100u && !(c.ic_flags&0x280000u) &&
                d.get(D::NvmChannelFlagsVersion)==1 && d.get(D::NvmFlags149)==0x74b &&
                m.matches149ProbeProfile(generation);
        }
        if(targetChannel==6)return ItlIbss::channel6ProfileAllowed(6,c.ic_freq,c.ic_flags,d.get(D::NvmFlags6),
            d.get(D::NvmChannelFlagsVersion)==1,m,uint32_t(h->com.sc_generation));
        return d.get(D::NvmChannelFlagsVersion)==1 && c.ic_freq==5745 &&
            (c.ic_flags&0x10100u)==0x10100u && !(c.ic_flags&0x280200u) &&
            (d.get(D::NvmFlags149)&0xbu)==0xbu && !(d.get(D::NvmFlags149)&0x90u) &&
            m.permitsActiveIbss(149,uint32_t(h->com.sc_generation));
    }
    static bool wideAllowed(ItlIwm *h,unsigned primary){
        const auto first=ItlAwdl::wide80First(primary);
        const auto &ic=h->com.sc_ic;
        const auto sta=ic.ic_bss;
        if(!first || !sta || !sta->ni_chan || sta->ni_chan==IEEE80211_CHAN_ANYC)return false;
        // Keep the wide listener out of an overlapping station channel with a different primary.
        const auto home=ieee80211_chan2ieee(&h->com.sc_ic,sta->ni_chan);
        const int center=5000+5*int(first+6);
        if(sta->ni_chw>=IEEE80211_CHAN_WIDTH_40 && IEEE80211_IS_CHAN_5GHZ(sta->ni_chan)){
            const int span=sta->ni_chw==IEEE80211_CHAN_WIDTH_160?80:sta->ni_chw==IEEE80211_CHAN_WIDTH_40?20:40;
            const int homeCenter=sta->ni_chan->ic_center_freq1;
            if(!homeCenter || sta->ni_chw==IEEE80211_CHAN_WIDTH_80P80)return false;
            if(center-homeCenter<40+span && homeCenter-center<40+span &&
               (home!=primary || span>40))return false;
        }
        for(unsigned ch=first;ch<first+16;ch+=4)
            if(!(ic.ic_channels[ch].ic_flags&IEEE80211_CHAN_VHT80) ||
               !h->awdlMcc80.has(ch) || !transmitAllowed(h,ch,false,true,false))return false;
        return true;
    }
    bool sourceMatches(const uint8_t source[6]){
        const auto &trace=hal->awdlListenerContextTrace;
        const uint8_t awdlBssid[6]={0,0x25,0,0xff,0x94,0x73};
        const auto *c=trace.currentMacImage(ticket);
        return c && !memcmp(c->node_addr,source,6) &&
               (ItlP2p::listenerWildcardBssid(ticket.role,trace.action)?!memcmp(c->bssid_addr,"\xff\xff\xff\xff\xff\xff",6):!memcmp(c->bssid_addr,awdlBssid,6)) &&
               le32toh(c->filter_flags)==(trace.peerLane.filter.narrow?IWM_MAC_FILTER_ACCEPT_GRP:ItlP2p::listenerRxFilter(ticket.role,trace.action)) &&
               ItlP2p::listenerTxProfileMatches(*c,targetChannel<=14);
    }
    bool current(){
        const auto &control=hal->awdlListenerContextTrace.control;
        const bool wide=hal->awdlSharedNative.active?hal->awdlSharedNative.wide80:(control.active && control.wide80);
        return !stopped && hal->getMainWorkLoop()->inGate() && !hal->dmaDetaching &&
        hal->awdlSharedMacResources.current(ticket,hal->awdlCoexistResources.view(),uint32_t(hal->com.sc_generation),hal->dmaEpoch) &&
        hal->awdlListenerStation.confirmedPresent(ticket) && hal->awdlListenerStation.queueEvidence()==2 &&
        hal->awdlListenerContextTrace.power.ready(ticket) && transmitAllowed(hal,targetChannel,probe149,native149) &&
        (!wide || wideAllowed(hal,targetChannel));}
    bool start(const ItlP2p::SharedMacResources::Ticket &t,const uint8_t source[6],uint32_t gp2,unsigned channel) {
        uint8_t frame[40];if(!ItlAwdl::buildAuxTxProbe(source,gp2,frame))return false;
        return startFrame(t,source,channel,frame,sizeof(frame));
    }
    bool singleInShortGrant=false;
    void selectDataLane(const uint8_t *frame,size_t length){
        const auto &native=hal->awdlSharedNative;
        const auto now=itlAwdlRocNowNs();
        if(hal->awdlListenerContextTrace.peerLane.disabledSerial!=ticket.serial && native.active && native.dataPrepared &&
           native.transferRecent(now) && (native.quicTx(native.claimedTx,now) || native.tcpTransferTx(native.claimedTx,now)) && ItlAwdl::dataPlainFrameValid(frame,length) &&
           hal->awdlListenerContextTrace.peerLane.matches(ticket.serial,frame+4)){
            queueId=IWM_AWDL_PEER_QUEUE;stationId=IWM_AWDL_PEER_STA;
            const auto &ba=hal->awdlListenerContextTrace.peerLane.txBa;
            if(!singleInShortGrant && ba.ready(now) && native.aggregateTxPacket(native.claimedTx,now) &&
               (native.claimedTx.bytes[20]!=17 || native.confirmedUpload(native.claimedTx.bytes,native.claimedTx.length,now)) &&
               native.transferHt.fresh(ticket.generation,now) && !native.transferRate.htDisabled && !native.transferRate.unsupported &&
               hal->com.sc_nvm.sku_cap_11n_enable && (hal->com.sc_ic.ic_channels[targetChannel].ic_flags&IEEE80211_CHAN_HT20) &&
               (native.transferHt.mcs & hal->com.sc_ic.ic_sup_mcs[0] & (1u<<(ba.rate&7))))queueId=IWM_AWDL_AGG_QUEUE;
        }
    }
    bool peerLaneCurrent(const uint8_t *frame)const{
        const auto &lane=hal->awdlListenerContextTrace.peerLane;
        return queueId==2 || (lane.matches(ticket.serial,frame+4) &&
            (queueId!=IWM_AWDL_AGG_QUEUE || lane.txBa.ready(itlAwdlRocNowNs())));
    }
    bool prepareControl(const ItlP2p::SharedMacResources::Ticket &t,const uint8_t source[6],unsigned channel,const uint8_t *frame,size_t length){
        ticket=t;targetChannel=channel;evidence.channel=channel;
        if(!frame || length<=40 || length>sizeof(buffer.storage)){evidence.error=evidence.InvalidFrame;return false;}
        if(!transmitAllowed(hal,channel,probe149,native149)){evidence.error=evidence.ChannelDenied;return false;}
        if(!current()){evidence.error=evidence.ResourceChanged;return false;}
        if(!stationCurrent()){evidence.error=evidence.StationChanged;return false;}
        if(!sourceMatches(source)){evidence.error=evidence.SourceChanged;return false;}
        selectDataLane(frame,length);
        evidence.error=prepare(frame,length,source,buffer);return !evidence.error;
    }
    bool startFrame(const ItlP2p::SharedMacResources::Ticket &t,const uint8_t source[6],unsigned channel,const uint8_t *frame,size_t length,ItlSharedManagementTx *first=nullptr,unsigned retired=0) {
        ticket=t;targetChannel=channel;evidence.channel=channel;
        const bool data=(hal->awdlListenerContextTrace.action==13 || hal->awdlListenerContextTrace.action==14) && ItlAwdl::dataPlainFrameValid(frame,length);
        const bool ba=hal->awdlListenerContextTrace.action==14 &&
            hal->awdlListenerContextTrace.peerLane.controlCurrent(frame,length,t.serial);
        if(!frame || (length<40 && !ba) || length>sizeof(buffer.storage) || (!data && frame[0]!=0xd0) || frame[1] ||
           (endpoint.required && memcmp(source,endpoint.local,6))){evidence.error=evidence.InvalidFrame;return false;}
        if(!current()){evidence.error=evidence.ResourceChanged;return false;}
        if(!stationCurrent()){evidence.error=evidence.StationChanged;return false;}
        if(!sourceMatches(source)){evidence.error=evidence.SourceChanged;return false;}
        auto &native=hal->awdlSharedNative;
        const bool nativeFrame=hal->awdlListenerContextTrace.action==14 && native.active;
        const bool directedMi=nativeFrame && !ba && !data && length>40 && !(frame[4]&1) && frame[30]==3;
        if(directedMi && (!gItlNativeUmi.waiting(hal,native.epoch) || !gItlNativeUmi.frameMatches(frame,length))){
            evidence.error=evidence.InvalidFrame;discardBuffer(buffer);return false;
        }
        if(nativeFrame && !hal->awdlSharedNativeRoleReady()){evidence.error=evidence.RoleChanged;discardBuffer(buffer);return false;}
        if(ba){
            const bool bulk=native.transferRecent(itlAwdlRocNowNs());
            if(!nativeFrame || !native.peerReady(hal->awdlNativeDiscovery,frame+4) ||
               (bulk && memcmp(native.transferPeer,frame+4,6)) || (!bulk && (ItlAwdl::txBaRequest(frame,length) || ItlAwdl::txBaClose(frame,length))))return false;
        }
        if(nativeFrame && !ba && (native.frameBytes!=length ||
            memcmp(native.frame,frame,length) || (data&&!native.dataPrepared))){evidence.error=evidence.InvalidFrame;discardBuffer(buffer);return false;}
        if(data && !nativeFrame){const auto &trace=hal->awdlListenerContextTrace;const auto &lease=trace.residency;
            if(ticket.role!=6 || (channel!=6 && !(native149 && channel==149)) ||
               channel!=trace.control.radioChannel || !trace.control.active || !trace.control.nativeIdentity ||
               !trace.control.warmupDone || trace.control.count<2 || !trace.control.schedule.psf || !trace.control.schedule.mif ||
               !trace.dataAttempted || length!=sizeof(trace.dataWire) || memcmp(frame,trace.dataWire,length) ||
               !lease.count || ItlP2p::ListenerTimeEvent::read(lease.events[lease.count-1].add+8)!=9){discardBuffer(buffer);return false;}}
        if(ba){queueId=IWM_AWDL_PEER_QUEUE;stationId=IWM_AWDL_PEER_STA;}
        if(!held && nativeFrame && data)selectDataLane(frame,length);
        if(!peerLaneCurrent(frame)){evidence.error=evidence.PeerLaneChanged;discardBuffer(buffer);return false;}
        if(first && (first->queueId!=queueId || first->stationId!=stationId))return false;
        const mbuf_t predecessor=first?first->held:nullptr;
        if(first && (!predecessor || !data || !nativeFrame || !first->evidence.owner.pending ||
           first->ticket.serial!=t.serial || first->evidence.residencyUid!=hal->awdlListenerContextTrace.residency.uid() ||
           memcmp(first->buffer.frame+4,frame+4,6)))return false;
        const unsigned slot=unsigned(hal->com.txq[queueId].cur);
        evidence.error=held?(replacePrepared(frame,length,buffer)?0:127):prepare(frame,length,source,buffer,predecessor);
        if(evidence.error){discardBuffer(buffer);return false;}
        iwm_device_cmd command;struct iwm_tfd tfd;uint16_t scheduler=0;
        const uint8_t valid=hal->iwm_fw_valid_tx_ant(&hal->com);
        const bool probe=hal->awdlListenerContextTrace.action==12;
        const bool warmup=(hal->awdlListenerContextTrace.action==11 || hal->awdlListenerContextTrace.action==13 || hal->awdlListenerContextTrace.action==14) && ticket.role==6 && length==40;
        const bool use149=targetChannel==149 &&
            ((probe && probe149) || (warmup && hal->awdlListenerContextTrace.action==14));
        if((probe || warmup) && (length!=40 || ticket.role!=6 || (targetChannel!=6 && !use149))){
            discardBuffer(buffer);return false;
        }
        const bool preferred=(probe || hal->awdlListenerContextTrace.action==11 || hal->awdlListenerContextTrace.action==13 || hal->awdlListenerContextTrace.action==14) && ticket.role==6 && targetChannel==6;
        const uint8_t antenna=ItlP2p::SharedManagementTx::managementAntenna(valid,hal->com.non_shared_ant,preferred);
        evidence.validAntenna=valid;evidence.nonSharedAntenna=hal->com.non_shared_ant;
        evidence.selectedAntenna=antenna;evidence.antennaPolicy=preferred?1:0;
        const auto now=itlAwdlRocNowNs();
        auto rate=ItlIbss::listenerOfdmRate(nativeFrame && data,targetChannel,frame,length);
        if(directedMi)evidence.requestedRate=uint16_t(ItlIbss::ListenerOfdmRate::Mbps6);
        bool bulkAck=false,shortBulk=false;
        if(nativeFrame && data && !(frame[4]&1)){
            const auto &packet=native.claimedTx;
            const bool tcpAirDrop=ItlAwdl::SharedNativeDiscovery::airDropTcp(ItlAwdl::SharedNativeDiscovery::tcpFlow(packet));
            const bool quic=native.quicTx(packet,now);
            const bool transfer=native.transferRecent(now) && !memcmp(frame+4,native.transferPeer,6);
            if(transfer && (length>=1024 || queueId==IWM_AWDL_AGG_QUEUE) &&
               (quic || tcpAirDrop)){
                const auto &ic=hal->com.sc_ic;
                const bool ht=hal->com.sc_nvm.sku_cap_11n_enable &&
                    (ic.ic_channels[channel].ic_flags & IEEE80211_CHAN_HT20) &&
                    native.transferHt.fresh(ticket.generation,now) && (!packet.softwareRetries || (queueId==IWM_AWDL_AGG_QUEUE && !packet.basicRetry()));
                const uint8_t mask=ht?uint8_t(native.transferHt.mcs & ic.ic_sup_mcs[0]):0;
                evidence.requestedRate=native.transferRate.request(uint8_t(channel),mask);
                if(queueId==IWM_AWDL_AGG_QUEUE){
                    const auto negotiated=hal->awdlListenerContextTrace.peerLane.txBa.rate;
                    if(!(mask&(1u<<(negotiated&7))) || native.transferRate.htDisabled || native.transferRate.unsupported){
                        evidence.error=evidence.AggregateRateChanged;discardBuffer(buffer);return false;
                    }
                    evidence.requestedRate=negotiated;
                }
                bulkAck=evidence.requestedRate!=0;
            }else if((tcpAirDrop || quic) && !packet.softwareRetries){
                // Keep the basic rate for short frames, including an active transfer's return path.
                shortBulk=native.shortBulkUnicast(packet,now);
                evidence.requestedRate=uint8_t(ItlIbss::ListenerOfdmRate::Mbps6);
            }
            if(evidence.requestedRate)rate=ItlIbss::ListenerOfdmRate(evidence.requestedRate);
        }
        if(queueId==IWM_AWDL_AGG_QUEUE && !bulkAck){
            evidence.error=evidence.AggregateRateChanged;discardBuffer(buffer);return false;
        }
        if(!current() || !stationCurrent() || !canStage(slot,predecessor) ||
           !ItlIbss::monitorStationDescriptor(false,stationId,queueId,buffer.frame,buffer.length,buffer.commandAddress,
               buffer.scratchAddress,buffer.segments,buffer.count,slot,antenna,targetChannel<=14?3:0,
               ItlIbss::kListenerTxLifetimeUs,command,tfd,scheduler,rate,ba || evidence.requestedRate!=0,queueId==IWM_AWDL_AGG_QUEUE?hal->awdlListenerContextTrace.peerLane.txBa.next:-1)){
            evidence.error=120;discardBuffer(buffer);return false;
        }
        if(queueId==IWM_AWDL_PEER_QUEUE)
            reinterpret_cast<iwm_tx_cmd*>(command.data)->tid_tspec=IWM_MAX_TID_COUNT; // Plain, non-QoS data.
        auto controller=hal->getController();
        if(controller && length==40){auto record=OSDictionary::withCapacity(3);
            if(record){const void *data[]={frame,&command,&tfd};const unsigned bytes[]={unsigned(length),sizeof(command),sizeof(tfd)};
                const char *names[]={"Frame","Command","Descriptor"};
                for(unsigned i=0;i<3;++i){auto value=OSData::withBytes(data[i],bytes[i]);if(value){record->setObject(names[i],value);value->release();}}
                controller->setProperty("AWDLListenerManagementSubmission",record);record->release();}}
        if(length==40)schedulerSnapshot(0);
        // Property allocation and native NIC access precede the final ownership check.
        if(!current() || !stationCurrent() || !canStage(slot,predecessor) || (hal->iwm_fw_valid_tx_ant(&hal->com)&antenna)!=antenna){discardBuffer(buffer);evidence.error=125;return false;}
        // Full control frames carry a proposed GP2 transmit time; stale metadata cannot authorize a send.
        bool stableSlot=false;
        if(ba || length>40 || probe || warmup){
            // A queued aggregate prefix needs its doorbell before this window ends.
            const bool waitForNic=!first || queueId!=IWM_AWDL_AGG_QUEUE;
            if(!hal->iwm_nic_lock(&hal->com,waitForNic)){discardBuffer(buffer);evidence.error=126;return false;}
            const auto gp2=hal->iwm_read_prph(&hal->com,IWM_DEVICE_SYSTEM_TIME_REG);hal->iwm_nic_unlock(&hal->com);
            const auto &residency=hal->awdlListenerContextTrace.residency;
            const auto checkNs=itlAwdlRocNowNs();
            const bool peerOnly=nativeFrame && data && native.advertisedDelay(gp2)!=0;
            if(nativeFrame && data && !(frame[4]&1)){
                const auto *peer=ItlAwdl::peerTableFind(native.peers,frame+4);
                stableSlot=peer && peer->timing.stableSlots;
            }
            const bool feedback=peerOnly && native.receiveFeedback(native.claimedTx,checkNs,true);
            const bool upload=peerOnly && native.uploadWindowPacket(native.claimedTx,checkNs);
            uint32_t peerRemaining=0;
            const bool uploadBa=ba && (ItlAwdl::txBaRequest(frame,length) || ItlAwdl::txBaClose(frame,length));
            const bool receiveBaAnswer=ba && ItlAwdl::rxBaAnswer(frame,length);
            const unsigned failure=length>40 && !data && !ItlP2p::SharedManagementTx::controlTimestampCurrent(buffer.frame,length,gp2)?128:
                !residency.mayTransmit(ticket,gp2,probe,(ba || directedMi || bulkAck || peerOnly || stableSlot)?ItlIbss::kListenerTxLifetimeUs:0)?129:
                (nativeFrame && data && (!native.peerReady(hal->awdlNativeDiscovery,frame+4)||
                 !native.dataWindowCurrent(gp2,checkNs,&peerRemaining,&hal->awdlNativeDiscovery)))?133:
                (directedMi && (!gItlNativeUmi.waiting(hal,native.epoch) || !gItlNativeUmi.flight ||
                 checkNs>=gItlNativeUmi.deadlineNs || !native.peerReady(hal->awdlNativeDiscovery,frame+4)))?133:
                ((ba || directedMi) && (uploadBa?
                 native.uploadBaVisitDelay(hal->awdlNativeDiscovery,frame+4,gp2,checkNs,&peerRemaining):
                 native.dataVisitDelay(frame+4,gp2,checkNs,0,&peerRemaining,nullptr,false,nullptr,receiveBaAnswer))!=0)?133:
                ((ba || directedMi) && peerRemaining<ItlIbss::kListenerTxLifetimeUs)?133:
                (!current() || !stationCurrent() || !canStage(slot,predecessor))?130:0;
            if(failure){discardBuffer(buffer);evidence.error=failure;return false;}
            evidence.residentUpload=upload;
            evidence.residentFeedback=feedback;
            // dataWindowCurrent rechecks the exact tuple and compatible peer slot, including basic-rate replies.
            if((peerOnly || stableSlot) && peerRemaining<ItlIbss::kListenerTxLifetimeUs){
                discardBuffer(buffer);evidence.error=133;return false;
            }
            // The first group is already running during refill. Reserve one more
            // firmware lifetime for the aggregate, independent of allocation groups.
            const bool aggregate=queueId==IWM_AWDL_AGG_QUEUE;
            const bool refill=aggregate && first && olderCount+1>=ItlAwdl::PeerTxBa::FirstDoorbell;
            const unsigned fullUs=ItlIbss::kListenerBulkLifetimeUs;
            const unsigned shortUs=ItlIbss::kListenerTxLifetimeUs;
            if(refill){
                const auto lifetime=residency.refillLifetime(ticket,gp2,peerRemaining,fullUs,shortUs);
                if(!bulkAck || !lifetime || retired>olderCount+1 ||
                   (lifetime==shortUs && !hal->awdlListenerContextTrace.peerLane.txBa.shortRefillAllowed(olderCount+1-retired))){discardBuffer(buffer);evidence.error=133;return false;}
                evidence.shortRefill=lifetime==shortUs;
                ItlIbss::listenerBulkRetry(command,lifetime);
            }else{
                const auto fits=[&](unsigned us){
                    return peerRemaining>=us && (aggregate?residency.aggregateFits(ticket,gp2,us):
                        residency.mayTransmit(ticket,gp2,false,us));
                };
                if((aggregate && !fits(shortUs)) || (first && (!bulkAck || !fits(fullUs)))){
                    discardBuffer(buffer);evidence.error=133;return false;
                }
                if(!singleInShortGrant && (bulkAck || shortBulk) && fits(fullUs))ItlIbss::listenerBulkRetry(command);
            }
        }
        if(ticket.role==6 && (ba || length>40 || probe || warmup)){const auto &lease=hal->awdlListenerContextTrace.residency;
            const auto &event=lease.events[lease.count-1];evidence.residencyUid=lease.uid();evidence.residencyFragment=event.fragmentSerial;
            evidence.residencyReceiveRequired=probe;
            evidence.residencyEventScope=warmup?1:(!probe && (ba || length>40) && ItlP2p::ListenerTimeEvent::read(event.add+8)==9?2:0);
            evidence.residencyWitnessGp2=event.witnessGp2;evidence.residencyWitnessNs=event.witnessNs;}
        if(nativeFrame && (!hal->awdlSharedNativeRoleReady() ||
            (!ba && native.preparedServiceRevision && native.preparedServiceRevision!=ItlAwdl::currentOobRevision()))){discardBuffer(buffer);evidence.error=132;return false;}
        // Publish ownership before the first descriptor or doorbell write. No gate release below.
        if(!peerLaneCurrent(frame)){evidence.error=evidence.PeerLaneChanged;discardBuffer(buffer);return false;}
        if(ba && !hal->awdlListenerContextTrace.peerLane.controlCurrent(frame,length,t.serial)){discardBuffer(buffer);return false;}
        if(!evidence.begin(ticket.generation,ticket.dmaEpoch,ticket.serial,slot,itlAwdlRocNowNs(),uint16_t(length),data?8:0xd0,queueId)){
            evidence.error=121;discardBuffer(buffer);return false;
        }
        if(directedMi){umiEpoch=native.epoch;umiToken=gItlNativeUmi.queued;}
        if(evidence.residentUpload)++native.residentUploadFrames;
        if(stableSlot)++native.stableSlotFrames;
        if(nativeFrame)hal->awdlListenerContextTrace.residency.frameSubmitted(evidence.residencyUid,evidence.submittedNs,data);
        if(queueId==IWM_AWDL_PEER_QUEUE)++hal->awdlListenerContextTrace.peerLane.submissions;
        if(queueId==IWM_AWDL_AGG_QUEUE){
            auto &ba=hal->awdlListenerContextTrace.peerLane.txBa;
            ++hal->awdlListenerContextTrace.peerLane.txBaQosSubmitted;
            if(native.claimedTx.windowRetry)++hal->awdlListenerContextTrace.peerLane.txBaTailResubmitted;
            if(first)++hal->awdlListenerContextTrace.peerLane.txBaPairsSubmitted;
            const bool wide=ba.wideTableChannel && ba.wideTableChannel==targetChannel && native.wide80 &&
                (hal->iwm_fw_valid_tx_ant(&hal->com)&3)==3 && native.transferHt.fresh(ticket.generation,evidence.submittedNs) &&
                native.transferHt.receivesVhtTwo();
            const auto peerMax=wide?ItlAwdl::listenerVhtTwoMax(native.transferHt.vhtRxMap):0;
            reinterpret_cast<iwm_tx_cmd*>(command.data)->initial_rate_index=
                native.transferRate.wideIndex(ba.wideTableMax,peerMax,evidence.requestedVhtMcs);
            if(evidence.requestedVhtMcs)++native.htReceipts.wideRequested;
            evidence.qosSequence=ba.next;ba.lastUse=evidence.submittedNs;ba.next=(ba.next+1)&4095;
        }
        stage(slot,buffer,command,tfd,scheduler);
        if(nativeFrame && data)native.noteSubmittedSyn(hal->awdlNativeDiscovery,native.claimedTx,evidence.submittedNs);
        if(queueId!=IWM_AWDL_AGG_QUEUE)doorbell();
        if(directedMi){
            gItlNativeUmi.staged(targetChannel,evidence.residencyUid);
            hal->awdlNativeUmiPublish();
        }
        return true;
    }
    // Raw scheduler observations are never completion or DMA retirement proof.
    void schedulerSnapshot(unsigned phase){
        if(phase>=4)return;
        auto &s=evidence.scheduler[phase];s={};s.result=1;
        s.atNs=itlAwdlRocNowNs();s.generationBefore=uint32_t(hal->com.sc_generation);s.dmaBefore=hal->dmaEpoch;
        if(!current() || !stationCurrent())return;
        if(!hal->iwm_nic_lock(&hal->com)){s.result=2;return;}
        auto &sc=hal->com;const auto &q=sc.txq[queueId];
        s.writePointer=hal->iwm_read_prph(&sc,IWM_SCD_QUEUE_WRPTR(queueId));
        s.readPointer=hal->iwm_read_prph(&sc,IWM_SCD_QUEUE_RDPTR(queueId));
        s.queueStatus=hal->iwm_read_prph(&sc,IWM_SCD_QUEUE_STATUS_BITS(queueId));
        s.enableControl=hal->iwm_read_prph(&sc,IWM_SCD_EN_CTRL);
        s.active=hal->iwm_read_prph(&sc,IWM_SCD_ACTIVE);
        s.descriptorBaseMatches=IWM_READ(&sc,IWM_FH_MEM_CBBC_QUEUE(queueId))==uint32_t(q.desc_dma.paddr>>8);
        s.hostCur=q.cur;s.hostTail=q.tail;s.hostQueued=q.queued;
        static_assert(IWM_FH_TCSR_CHNL_NUM==8,"bounded legacy FH channel geometry");
        s.gp2=hal->iwm_read_prph(&sc,IWM_DEVICE_SYSTEM_TIME_REG);
        s.txfact=hal->iwm_read_prph(&sc,IWM_SCD_TXFACT);s.gpControl=hal->iwm_read_prph(&sc,IWM_SCD_GP_CTRL);
        s.fhConfig=IWM_READ(&sc,IWM_FH_TCSR_CHNL_TX_CONFIG_REG(3));
        s.fhCredit=IWM_READ(&sc,IWM_FH_TCSR_CHNL_TX_CREDIT_REG(3));s.fhError=IWM_READ(&sc,IWM_FH_TSSR_TX_ERROR_REG);
        s.flowStatus=IWM_READ(&sc,IWM_FH_TSSR_TX_STATUS_REG);
        for(unsigned i=0;i<8;++i)s.flowTrb[i]=IWM_READ(&sc,IWM_FH_TX_TRB_REG(i));
        hal->iwm_nic_unlock(&sc);
        // iwm_read_mem takes its own NIC lock; never nest it inside the register lock.
        if(s.generationBefore!=uint32_t(sc.sc_generation) || s.dmaBefore!=hal->dmaEpoch || !current() || !stationCurrent()){
            s.generationAfter=uint32_t(sc.sc_generation);s.dmaAfter=hal->dmaEpoch;s.result=3;return;
        }
        if(phase<2)s.memoryError=sc.sched_base?hal->iwm_read_mem(&sc,sc.sched_base+IWM_SCD_CONTEXT_QUEUE_OFFSET(queueId),s.context,2):EINVAL;
        if(phase<2 && !s.memoryError)s.memoryError=hal->iwm_read_mem(&sc,sc.sched_base+IWM_SCD_TX_STTS_QUEUE_OFFSET(queueId),s.txStatus,4);
        if(phase<2 && !s.memoryError)s.memoryError=hal->iwm_read_mem(&sc,sc.sched_base+IWM_SCD_TRANS_TBL_OFFSET_QUEUE(queueId),&s.ratidWord,1);
        s.generationAfter=uint32_t(sc.sc_generation);s.dmaAfter=hal->dmaEpoch;
        const bool stable=s.generationBefore==s.generationAfter && s.dmaBefore==s.dmaAfter && current() && stationCurrent();
        s.result=!stable?3:s.memoryError?5:4;
    }
    void publish(){
        hal->awdlListenerContextTrace.management=evidence;
#ifdef AIRPORT_VTD
        if(hal->awdlSharedNative.active && !hal->awdlSharedNative.stopping && !evidence.error && !stopped)return;
#endif
        hal->awdlListenerContextPublish();
    }
};
struct ItlNativeTxPair {
    ItlSharedManagementTx second,third,fourth;
    ItlAwdl::NativeDiscoverySession::Packet firstPacket,packets[3];
    uint8_t ids[ItlAwdl::PeerTxBa::MaxInFlight-1]={};
    struct Receipt { uint8_t raw[64]={};uint64_t at=0;bool revoked=false,inWindow=false; } receipts[ItlAwdl::PeerTxBa::MaxInFlight];
    static constexpr unsigned Capacity=ItlAwdl::PeerTxBa::MaxInFlight;
    static_assert(Capacity<=64 && Capacity%4==0,"four-descriptor groups within one BA bitmap");
    decltype(second.held) buffers[Capacity]={};
    unsigned retiredPrefix=0;
    bool refillReady=false,refillClosed=false;
    struct Refill {
        ItlSharedManagementTx a,b,c,d;
        decltype(firstPacket) packets[4];
        explicit Refill(ItlIwm *h):a(h),b(h),c(h),d(h){}
    };
    Refill *refills[Capacity/4-1]={};
    explicit ItlNativeTxPair(ItlIwm *h):second(h),third(h),fourth(h){}
    ~ItlNativeTxPair(){for(auto group:refills)delete group;}
    unsigned count=1,notifiedCount=0;
    uint64_t aggregateGroups[Capacity]={};
    bool prepareRefill(ItlIwm *h,unsigned i){
        if(i<4 || i>=ItlAwdl::PeerTxBa::MaxInFlight)return false;
        auto &refill=refills[i/4-1];
        if(!refill)refill=new Refill(h);
        return refill!=nullptr;
    }
    decltype(firstPacket) &packet(unsigned i){
        if(!i)return firstPacket;
        return i<4?packets[i-1]:refills[i/4-1]->packets[i%4];
    }
    ItlSharedManagementTx &member(ItlSharedManagementTx &first,unsigned i){
        switch(i){
        case 0:return first;
        case 1:return second;
        case 2:return third;
        case 3:return fourth;
        }
        auto &group=*refills[i/4-1];
        switch(i%4){
        case 0:return group.a;
        case 1:return group.b;
        case 2:return group.c;
        default:return group.d;
        }
    }
    bool owns(ItlSharedManagementTx &first){
        if(!count || count>ItlAwdl::PeerTxBa::MaxInFlight)return false;
        for(unsigned i=4;i<count;i+=4)if(!refills[i/4-1])return false;
        for(unsigned i=0;i<count;++i){
            auto &tx=member(first,i);
            if(!tx.held || tx.held!=tx.buffer.m || tx.ticket.serial!=first.ticket.serial ||
               tx.ticket.dmaEpoch!=first.ticket.dmaEpoch || tx.ticket.generation!=first.ticket.generation ||
               tx.queueId!=first.queueId || tx.stationId!=first.stationId ||
               tx.evidence.owner.index!=((first.evidence.owner.index+i)&255))return false;
            buffers[i]=tx.held;
        }
        return first.matchingBatch(first.evidence.owner.index,buffers,count);
    }
    bool reclaimMember(ItlSharedManagementTx &first,unsigned i){
        for(unsigned j=i;j<count;++j)buffers[j]=member(first,j).held;
        auto &tx=member(first,i);
        return tx.reclaimBatch(tx.evidence.owner.index,tx.stationId,tx.buffer,buffers+i,count-i);
    }
    void noteAggregate(ItlSharedManagementTx &first,uint64_t members,uint32_t rate){
        // A retry can form a different aggregate with some of the same descriptors.
        for(auto &group:aggregateGroups)if(group&members)group=0;
        aggregateGroups[__builtin_ctzll(members)]=members;
        for(unsigned i=0;i<count;++i)if(members&(uint64_t(1)<<i))member(first,i).evidence.aggregateRate=rate;
    }
    uint64_t confirmedAggregate(uint64_t progressed,const iwm_ba_notif &ba){
        uint64_t candidate=0,retired=0;
        bool ambiguous=false;
        for(unsigned i=0;i<count;++i)if(receipts[i].at)retired|=uint64_t(1)<<i;
        for(auto &group:aggregateGroups){
            if(!(group&progressed))continue;
            if(ba.txed==__builtin_popcountll(group) && ba.txed_2_done){
                if(candidate)ambiguous=true;
                candidate=group;
            }
            if(!(group&~retired))group=0;
        }
        // A single SCD advance may cover two equally sized TX reports.
        if(!candidate || ambiguous)return 0;
        aggregateGroups[__builtin_ctzll(candidate)]=0;
        return candidate;
    }
    // The worker owns descriptor publication. A BA can release supply
    // credit while the unretired suffix still belongs to firmware.
    bool allowRefill(ItlSharedManagementTx &first){
        if(refillClosed || !first.calls || count<ItlAwdl::PeerTxBa::FirstDoorbell ||
           count>=Capacity || receipts[count-1].at)return false;
        const auto before=retiredPrefix;
        while(retiredPrefix<count && receipts[retiredPrefix].at){
            const auto &r=receipts[retiredPrefix];
            const auto &ev=member(first,retiredPrefix).evidence;
            if(!r.inWindow || r.revoked || !ev.baRetired || !ev.baAcknowledged){
                refillClosed=true;
                return false;
            }
            ++retiredPrefix;
        }
        return retiredPrefix>before;
    }
    bool receive(ItlSharedManagementTx &first,const iwm_rx_packet *packet,uint64_t dma){
        auto h=first.hal;
        unsigned i=0;
        while(i<count && member(first,i).evidence.owner.index!=packet->hdr.idx)++i;
        if(i==count || !owns(first))return false;
        auto &tx=member(first,i);auto &r=receipts[i];auto &e=tx.evidence;
        if(r.at || !e.responseMatches(packet,uint32_t(h->com.sc_generation),dma,tx.ticket.serial))return false;
        const size_t bytes=sizeof(iwm_rx_packet)+iwm_rx_packet_payload_len(packet);
        if(bytes>sizeof(r.raw))return false;
        if(first.queueId==IWM_AWDL_AGG_QUEUE)++h->awdlListenerContextTrace.peerLane.txBaQosSingles;
        memcpy(r.raw,packet,bytes);r.at=itlAwdlRocNowNs();
        auto &lease=h->awdlListenerContextTrace.residency;
        if(e.frameControl==8)lease.dataReply(e.residencyUid,r.at);
        r.revoked=first.evidence.residencyRevoked || !lease.same(tx.ticket);
        r.inWindow=!r.revoked && lease.eventCompletionInWindow(e.residencyUid,r.at,2);
        if(first.queueId==IWM_AWDL_AGG_QUEUE){
            const auto ssn=packet->data+sizeof(iwm_tx_resp)+sizeof(iwm_agg_tx_status);
            const unsigned retired=((ssn[0]|(unsigned(ssn[1])<<8))-first.evidence.qosSequence)&4095;
            // SCD retires a prefix. Only the indexed MPDU has this single-frame TX status.
            for(unsigned j=0;j<retired && retired<=count;++j){
                if(receipts[j].at)continue;
                auto &other=member(first,j).evidence;
                other.prefixRetired=true;other.responseBytes=uint32_t(bytes);memcpy(other.response,packet,bytes);
                receipts[j]=r;
            }
        }
        return finish(first);
    }
    bool finish(ItlSharedManagementTx &first){
        auto h=first.hal;
        if(!owns(first))return false;
        for(unsigned i=0;i<count;++i)if(!receipts[i].at)return false;
        for(unsigned i=0;i<count;++i)if(!reclaimMember(first,i))return false;
        if(first.queueId==IWM_AWDL_PEER_QUEUE)h->awdlListenerContextTrace.peerLane.completions+=count;
        for(unsigned j=0;j<count;++j){
            auto &ev=member(first,j).evidence;const auto &saved=receipts[j];
            ev.residencyRevoked=saved.revoked;ev.residencyCompletion=saved.inWindow;
            if(ev.baRetired || ev.prefixRetired)ev.completeBa(saved.at);
            else ev.completed(reinterpret_cast<const iwm_rx_packet*>(saved.raw),saved.at);
        }
        return true;
    }
    static void releaseAbandoned(ItlSharedManagementTx *&active){
        auto p=active;
        if(p->queueId==IWM_AWDL_AGG_QUEUE && !p->calls && !p->held && p->evidence.error==124){
            // The worker already relinquished this quarantined ring to its late response.
            active=nullptr;delete p;
        }
    }
    template<class Gate> static void publishCompletion(ItlSharedManagementTx *&active,Gate *gate){
        auto p=active;
        p->publish();gate->commandWakeup(p,false);
        releaseAbandoned(active);
    }
};
inline ItlSharedManagementTx::~ItlSharedManagementTx(){delete pair;if(held && !evidence.owner.pending)discardBuffer(buffer);if(bss)ieee80211_release_node(&hal->com.sc_ic,bss);}
static ItlSharedManagementTx *itlSharedManagementTx=nullptr;
#ifdef AIRPORT_VTD
bool ItlIwm::awdlSharedManagementResponse(const iwm_rx_packet *packet) {
    if(!packet)return false;
    auto p=itlSharedManagementTx;
    if(!p || p->hal!=this)return false;
    if(p->queueId==IWM_AWDL_AGG_QUEUE && packet->hdr.qid==p->queueId && packet->hdr.code==IWM_TX_CMD &&
       !packet->hdr.flags && iwm_rx_packet_payload_len(packet)>=sizeof(iwm_tx_resp)){
        const auto &tx=*reinterpret_cast<const iwm_tx_resp*>(packet->data);
        if(tx.frame_count>1){
            auto pair=p->pair;
            if(pair && getMainWorkLoop()->inGate() && !p->stopped && awdlListenerStation.owns(p->ticket) &&
               p->ticket.dmaEpoch==dmaEpoch && p->ticket.generation==uint32_t(com.sc_generation) &&
               pair->owns(*p) && tx.frame_count<=pair->count && tx.ra_tid==(IWM_AWDL_PEER_STA<<4) &&
               iwm_rx_packet_payload_len(packet)==sizeof(tx)+tx.frame_count*sizeof(iwm_agg_tx_status)+4){
                uint64_t members=0;
                for(unsigned j=0;j<tx.frame_count;++j){
                    unsigned i=0;while(i<pair->count && pair->member(*p,i).evidence.owner.index!=tx.status[j].idx)++i;
                    if(tx.status[j].qid!=p->queueId || i==pair->count || pair->receipts[i].at || (members&(uint64_t(1)<<i)))return true;
                    members|=uint64_t(1)<<i;
                }
                // One TX report covers the entire attempt, including retries that reuse descriptors.
                static_assert(offsetof(iwm_tx_resp,initial_rate)==4 && offsetof(iwm_tx_resp,wireless_media_time)==8,
                              "API 46 aggregate TX response layout");
                const auto rate=le32toh(tx.initial_rate);
                const auto mediaUs=le16toh(tx.wireless_media_time);
                auto &lane=awdlListenerContextTrace.peerLane;
                ++lane.txBaMultis;
                lane.txAggregateMembers+=tx.frame_count;
                lane.txAggregateMediaUs+=mediaUs;
                if(!mediaUs)++lane.txZeroMediaReports;
                if(!rate)++lane.txZeroRateReports;
                if(ItlAwdl::listenerVht80Two(rate)){
                    ++lane.txWideMcsReports[rate&15u];
                    lane.txWideMembers+=tx.frame_count;
                    lane.txWideMediaUs+=mediaUs;
                }
                pair->noteAggregate(*p,members,rate);
            }
            return true;
        }
    }
    if(p->pair && packet->hdr.qid==p->queueId){
        if(getMainWorkLoop()->inGate() && !p->stopped && awdlListenerStation.owns(p->ticket) &&
           p->pair->receive(*p,packet,dmaEpoch)){
            ItlNativeTxPair::publishCompletion(itlSharedManagementTx,getMainCommandGate());
        }
        return true;
    }
    if(getMainWorkLoop()->inGate() && !p->stopped){
        p->evidence.observeResponse(packet,uint32_t(com.sc_generation),dmaEpoch,p->ticket.serial,itlAwdlRocNowNs());
        awdlListenerContextTrace.management=p->evidence;
    }
    if(packet->hdr.qid!=p->queueId)return false;
    // An owned lane cannot fall through to ordinary STA cleanup, even on malformed/stale replies.
    if(!getMainWorkLoop()->inGate() || p->stopped || !awdlListenerStation.owns(p->ticket) ||
       !p->evidence.responseMatches(packet,uint32_t(com.sc_generation),dmaEpoch,p->ticket.serial) ||
       !p->matching(packet->hdr.idx))return true;
    ++p->calls;
    if(!p->reclaim(packet->hdr.idx,p->stationId,p->buffer)){p->evidence.error=122;--p->calls;return true;}
    if(p->queueId==IWM_AWDL_PEER_QUEUE)++awdlListenerContextTrace.peerLane.completions;
    if(p->queueId==IWM_AWDL_AGG_QUEUE)++awdlListenerContextTrace.peerLane.txBaQosSingles;
    const auto completed=itlAwdlRocNowNs();
    const auto &lease=awdlListenerContextTrace.residency;
    if(p->evidence.residencyEventScope || p->evidence.residencyFragment)p->evidence.residencyCompletion=!p->evidence.residencyRevoked && lease.same(p->ticket) &&
        (p->evidence.residencyEventScope?lease.eventCompletionInWindow(p->evidence.residencyUid,completed,p->evidence.residencyEventScope):
         lease.submissionCurrent(p->evidence.residencyUid,p->evidence.residencyFragment,p->evidence.residencyReceiveRequired) && lease.completionInWindow(completed,p->evidence.residencyReceiveRequired));
    if(p->evidence.frameControl==8)awdlListenerContextTrace.residency.dataReply(p->evidence.residencyUid,completed);
    p->evidence.completed(packet,completed);p->publish();
    getMainCommandGate()->commandWakeup(p,false);--p->calls;
    if(!p->calls && !p->held && p->umiEpoch){
        // The blocking worker already timed out. Its published DMA can only
        // retire on this matching hardware response or on physical device stop.
        const auto epoch=p->umiEpoch;
        const auto token=p->umiToken;
        const auto status=p->evidence.status;
        const auto ack=p->evidence.ackResult(p->ticket.generation,p->ticket.dmaEpoch,p->ticket.serial);
        itlSharedManagementTx=nullptr;delete p;
        itlSharedUmiFinish(getController(),this,epoch,token,true,
            ack==ItlP2p::SharedManagementTx::AckResult::Acked,status);
    }else if(p->stopped && !p->calls && !p->held){itlSharedManagementTx=nullptr;delete p;}
    else ItlNativeTxPair::releaseAbandoned(itlSharedManagementTx);
    return true;
}
bool ItlIwm::awdlPeerBlockAck(const iwm_rx_packet *packet){
    static_assert(sizeof(iwm_ba_notif)==28 && offsetof(iwm_ba_notif,bitmap)==12 &&
        offsetof(iwm_ba_notif,scd_ssn)==22 && sizeof(iwm_rx_packet)==8,"API46 BA wire");
    if(iwm_rx_packet_payload_len(packet)!=sizeof(iwm_ba_notif))return false;
    const auto &ba=*reinterpret_cast<const iwm_ba_notif*>(packet->data);
    if(le16toh(ba.scd_flow)!=IWM_AWDL_AGG_QUEUE)return false;
    auto p=itlSharedManagementTx;auto &lane=awdlListenerContextTrace.peerLane;
    if(!getMainWorkLoop()->inGate() || !p || p->hal!=this || p->queueId!=IWM_AWDL_AGG_QUEUE ||
       p->stopped || packet->hdr.flags || packet->hdr.code!=IWM_BA_NOTIF || ba.sta_id!=IWM_AWDL_PEER_STA || ba.tid ||
       !lane.matches(p->ticket.serial,ba.sta_addr) || !awdlListenerStation.owns(p->ticket) ||
       p->ticket.dmaEpoch!=dmaEpoch || p->ticket.generation!=uint32_t(com.sc_generation))return true;
    auto pair=p->pair;unsigned count=pair?pair->count:1;
    if(pair){
        if(!pair->owns(*p))return true;
        for(unsigned i=1;i<count;++i)
            if(pair->member(*p,i).evidence.qosSequence!=((p->evidence.qosSequence+i)&4095))return true;
    }else if(p->buffer.m!=p->held || !p->matching(p->evidence.owner.index))return true;
    const auto now=itlAwdlRocNowNs();auto &lease=awdlListenerContextTrace.residency;
    uint64_t progressed=0;
    for(unsigned i=0;i<count;++i){
        auto &ev=pair?pair->member(*p,i).evidence:p->evidence;
        if((pair && pair->receipts[i].at) || !ev.baProgress(packet,p->evidence.qosSequence,count))continue;
        progressed|=uint64_t(1)<<i;++lane.txBaFrames;if(ev.baAcknowledged)++lane.txBaAcked;
        lease.dataReply(ev.residencyUid,now);
        ev.residencyRevoked=p->evidence.residencyRevoked || !lease.same(p->ticket);
        ev.residencyCompletion=!ev.residencyRevoked && lease.eventCompletionInWindow(ev.residencyUid,now,2);
        if(pair){auto &r=pair->receipts[i];r.at=now;r.revoked=ev.residencyRevoked;r.inWindow=ev.residencyCompletion;}
    }
    if(!progressed)return true;
    const uint64_t members=pair?pair->confirmedAggregate(progressed,ba):0;
    if(members){
        const auto rate=pair->member(*p,unsigned(__builtin_ctzll(members))).evidence.aggregateRate;
        bool acked=false;
        for(unsigned i=0;i<count;++i)if((members&(uint64_t(1)<<i)) && pair->member(*p,i).evidence.coveredByBa(ba))acked=true;
        if(rate && acked){
        ++lane.txBaBatches;lane.txBaLastRate=rate;
        if(ba.txed==4)++lane.txBaFourConfirmed;
        if(ba.txed>4)++lane.txBaDeepConfirmed;
        if(ba.txed>8)++lane.txBaOverEightConfirmed;
        if(lane.txBa.awaitingRenewedBatch){
            lane.txBa.awaitingRenewedBatch=false;
            lane.recordBaEvent(lane.TxRenewedBatch,ba.tid,p->evidence.qosSequence,nullptr,uint32_t(now/1000000));
        }
        memcpy(lane.txBaLastProof,&ba,sizeof(ba));
        if(pair->firstPacket.bytes[20]==6)++lane.txBaTcpConfirmed;
        if(pair->firstPacket.bytes[20]==17)++lane.txBaQuicConfirmed;
        }
    }
    if(pair){
        if(pair->finish(*p))ItlNativeTxPair::publishCompletion(itlSharedManagementTx,getMainCommandGate());
        else if(pair->allowRefill(*p)){
            pair->refillReady=true;
            getMainCommandGate()->commandWakeup(p,false);
        }
        return true;
    }
    if(p->reclaim(p->evidence.owner.index,p->stationId,p->buffer))p->evidence.completeBa(now);
    else return true;
    ItlNativeTxPair::publishCompletion(itlSharedManagementTx,getMainCommandGate());return true;
}
void ItlIwm::awdlSharedManagementStopped() {
    auto p=itlSharedManagementTx;
    if(!p || p->hal!=this || !getMainWorkLoop()->inGate() || !com.sc_pcitag ||
       (com.sc_pcitag->configRead16(kIOPCIConfigCommand)&kIOPCICommandBusMaster))return;
    if(dmaDetaching)iwm_reset_rx_ring(&com,&com.rxq); // Detach has disabled the interrupt source.
    // Caller already reset the device and RX ring. Remaining TX rings are freed immediately afterward.
    p->stopped=true;
    if(p->evidence.owner.pending){
        const unsigned count=p->pair?p->pair->count:1;
        for(unsigned i=0;i<count;++i){
            auto &tx=p->pair?p->pair->member(*p,i):*p;
            const bool reclaimed=p->pair?p->pair->reclaimMember(*p,i):tx.reclaim(tx.evidence.owner.index,tx.stationId,tx.buffer);
            if(reclaimed)++tx.evidence.stopReclaimed;
            else{tx.evidence.error=123;tx.buffer.m=nullptr;tx.held=nullptr;}
            if(i)tx.evidence.owner.deviceQuiesced();
        }
        p->evidence.owner.deviceQuiesced();p->publish();
    }
    getMainCommandGate()->commandWakeup(p,false);
    if(!p->calls){itlSharedManagementTx=nullptr;delete p;}
}
#endif
