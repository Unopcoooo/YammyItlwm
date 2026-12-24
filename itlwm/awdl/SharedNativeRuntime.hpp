// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#ifdef AIRPORT_VTD
extern bool ItlNativeControlRoleAllowed(OSObject *,OSObject *,uint64_t,bool);
extern bool ItlNativeWarmParamsAllowed(OSObject *,OSObject *,uint64_t);
bool ItlIwm::awdlSharedNativeCurrent(bool retainDuringScan){
 if(!getMainWorkLoop()||!getMainWorkLoop()->inGate()||dmaDetaching||awdlIbssExclusive.ownsRadio)return false;
 const auto &n=awdlSharedNative;const auto &p=ItlAwdl::gDataPort;
 return !n.retuning&&n.matches(reinterpret_cast<uintptr_t>(p.owner),p.registeredLocal,uint32_t(com.sc_generation),dmaEpoch,itlAwdlRocNowNs())&&
  !p.releasePending&&!p.nativeSession&&!p.tx.enabled&&p.tx.empty()&&!p.hardware.pending&&
  !(com.sc_flags&(IWM_FLAG_HW_ERR|IWM_FLAG_RFKILL|IWM_FLAG_SHUTDOWN|IWM_FLAG_TE_ACTIVE))&&
  (retainDuringScan || !(com.sc_flags&(IWM_FLAG_SCANNING|IWM_FLAG_BGSCAN)))&&
  awdlNativeSearch.matches(n.epoch)&&awdlNativeSearch.phase==ItlAwdl::NativeSearchOwner::Phase::Searching&&
  !awdlNativeSearch.stopRequested&&!awdlNativeSearch.failure&&awdlNativeSearch.deadlineNs==n.endNs&&
  !awdlListenerContextTrace.state.admissionClosed&&
  awdlSharedMacResources.current(n.ticket,awdlCoexistResources.view(),uint32_t(com.sc_generation),dmaEpoch)&&
  awdlListenerStation.confirmedPresent(n.ticket)&&awdlListenerStation.queueEvidence()==2&&awdlListenerContextTrace.power.ready(n.ticket);
}
bool ItlIwm::awdlSharedNativeRoleReady(bool confirmed,bool retainDuringScan){
 const auto &n=awdlSharedNative;
 return awdlSharedNativeCurrent(retainDuringScan)&&n.roleAccepted&&n.epochHostNs&&(!confirmed||n.confirmed())&&
  ItlNativeControlRoleAllowed(getController(),ItlAwdl::gDataPort.owner,n.epoch,false);
}
IOReturn ItlIwm::awdlSharedNativeStartMaster(OSObject *owner,uint32_t period,bool warm){
 auto &n=awdlSharedNative;
 if(!awdlSharedNativeCurrent(n.roleAccepted)||owner!=ItlAwdl::gDataPort.owner||!ItlAwdl::NativeSyncProfile::supportsAdvertisementPeriod(period)||
    !(warm?ItlNativeWarmParamsAllowed(getController(),owner,n.epoch):ItlNativeControlRoleAllowed(getController(),owner,n.epoch,true)))return kIOReturnNotReady;
 if(n.roleAccepted)return awdlSharedNativeRoleReady(false,true)?kIOReturnSuccess:kIOReturnNotReady;
 if(n.paramsPrepared)period=n.requestedPeriod;
 if(warm&&!n.paramsPrepared)return kIOReturnNotReady;
 const auto before=itlAwdlRocNowNs();if(!iwm_nic_lock(&com))return kIOReturnNotReady;
 const auto gp2=iwm_read_prph(&com,IWM_DEVICE_SYSTEM_TIME_REG);iwm_nic_unlock(&com);const auto after=itlAwdlRocNowNs();
 if(!awdlSharedNativeCurrent()||after<before||after-before>2000000ULL||!n.schedule.arm(n.ticket.generation,after,n.endNs,64,n.extendedScope()))return kIOReturnNotReady;
 n.epochGp2=gp2;n.epochHostNs=before+(after-before)/2;n.schedule.psfPeriodTu=period;n.roleAccepted=true;
 return kIOReturnSuccess;
}
void ItlIwm::awdlSharedNativeLearnPeers(){
 auto &n=awdlSharedNative;auto &d=awdlNativeDiscovery;
 if(!awdlSharedNativeRoleReady(true)||!d.open||d.closed||!n.modelCurrent(uint32_t(com.sc_generation),itlAwdlRocNowNs())||!iwm_nic_lock(&com))return;
 const auto gp2=iwm_read_prph(&com,IWM_DEVICE_SYSTEM_TIME_REG);iwm_nic_unlock(&com);
 const auto now=itlAwdlRocNowNs();
 for(unsigned i=0;i<n.peers.count;++i)
  d.learnPeer(n.peers.peers[i],uint32_t(com.sc_generation),n.modelEpoch,gp2,n.radioChannel,&n.peers,now,n.transferRecent(now)?n.transferPeer:nullptr);
 for(auto &peer:d.peers)if(peer.key.valid() && !peer.retiring)peer.prepared=true;
 d.updatePeers();
 if(d.releaseEarlyOpen(n.peers,n.modelEpoch,n.radioChannel,now)){
  const auto &p=d.rx[(d.rxHead+d.rxCount-1)%d.RxCapacity];
  n.noteTransferPacket(p.bytes,p.length,true,now,nullptr,d.mifService.currentCompanionPort());
  getMainCommandGate()->commandWakeup(&awdlListenerContextTrace.control,false);
 }
}
void ItlIwm::awdlSharedNativeRxTcp(const void *wire,size_t bytes){
 auto &n=awdlSharedNative;
 if(!n.bsdOpened || !getMainWorkLoop()->inGate() || dmaDetaching ||
    n.ticket.generation!=uint32_t(com.sc_generation) || n.ticket.dmaEpoch!=dmaEpoch)return;
 const auto m=ItlAwdl::decodeRawRx(wire,bytes,true);
 if(!m.lengthValid || !m.addressValid || memcmp(m.receiver,n.local,6))return;
 const auto raw=static_cast<const uint8_t*>(wire);
 n.rxTcpTrace.append(raw+48,m.length,(raw[3]&IWM_RX_MPDU_MFLG2_PAD)?2:0,n.local,m,itlAwdlRocNowNs(),0,awdlNativeDiscovery.mifService.currentCompanionPort());
}
void ItlIwm::awdlSharedNativeReceive(const void *wire,size_t bytes,const ItlAwdl::RawRxMetadata &m){
 auto &n=awdlSharedNative;auto &lane=awdlListenerContextTrace.peerLane;
 const auto raw=static_cast<const uint8_t*>(wire);
 if(awdlSharedNativeCurrent(true) && m.channel==n.radioChannel && (m.macPhyIndex&15)==(n.ticket.mac&255) &&
    (m.macPhyIndex>>4)==(n.ticket.phy&255) && bytes>=48 && m.length>=26 && m.length<=bytes-48 &&
    raw[48]==0x88 && !memcmp(raw+52,n.local,6) && lane.matches(n.ticket.serial,raw+58) &&
    (m.status&IWM_RX_MPDU_RES_STATUS_SRC_STA_FOUND) && (raw[15]&31)==IWM_AWDL_PEER_STA){
    const unsigned tid=raw[48+24]&15;
    static_assert(offsetof(iwm_rx_mpdu_desc,reorder_data)==16,"API46 RX reorder descriptor");
    const uint32_t order=ItlP2p::ListenerTimeEvent::read(raw+16);
    auto win=tid<8?lane.rxBa[tid]:nullptr;
    const uint8_t awdlBssid[]={0,0x25,0,0xff,0x94,0x73};
    const bool explicitBa=(raw[72]&0x60)==0x60;
    if(tid<8 && !win && !(raw[49]&3) && (m.status&3)==3 &&
       (explicitBa || (m.ampdu && !(raw[72]&0x60))) && !memcmp(raw+64,awdlBssid,sizeof(awdlBssid)) &&
       ((order&IWM_RX_MPDU_REORDER_BAID_MASK)>>IWM_RX_MPDU_REORDER_BAID_SHIFT)==IWM_RX_REORDER_DATA_INVALID_BAID)
        lane.noteUnboundAggregate(tid,ItlAwdl::dataLe16(raw+70)>>4,m.gp2,itlAwdlRocNowNs(),raw[49]&8,explicitBa);
    if(win && win->installed && win->id==((order&IWM_RX_MPDU_REORDER_BAID_MASK)>>IWM_RX_MPDU_REORDER_BAID_SHIFT)){
        // This agreement disables A-MSDU. A subframe cannot advance the MPDU sequence alone.
        if((raw[3]&IWM_RX_MPDU_MFLG2_AMSDU) && raw[4]!=IWM_RX_MPDU_AMSDU_LAST_SUBFRAME)return;
        if(!win->seenSequence && (order&IWM_RX_MPDU_REORDER_BA_OLD_SN))return;
        const unsigned sn=(order&IWM_RX_MPDU_REORDER_SN_MASK)>>IWM_RX_MPDU_REORDER_SN_SHIFT;
        if(sn!=(ItlAwdl::dataLe16(raw+48+22)>>4)){
            if(!m.ampdu)awdlSharedNativeOrdered(wire,bytes,m);
            return;
        }
        if(win->modelEpoch!=n.modelEpoch){
            if(!n.peerReady(awdlNativeDiscovery,lane.address))return;
            win->present=0;win->modelEpoch=n.modelEpoch;
        }
        const auto now=itlAwdlRocNowNs();
        win->lastActivityNs=now;win->seenSequence=true;
        ++lane.baMpdu;
        win->receive(sn,order&IWM_RX_MPDU_REORDER_NSSN_MASK,raw,48+m.length,now,
            [&](const uint8_t *w,unsigned len){awdlSharedNativeOrdered(w,len,ItlAwdl::decodeRawRx(w,len,true),win->modelEpoch);});
        return;
    }
 }
 awdlSharedNativeOrdered(wire,bytes,m);
}
void ItlIwm::awdlSharedNativeOrdered(const void *wire,size_t bytes,const ItlAwdl::RawRxMetadata &m,uint32_t baModel){
 if(!awdlSharedNativeCurrent(true))return;
 auto &n=awdlSharedNative;auto &d=awdlNativeDiscovery;const auto now=itlAwdlRocNowNs();
 if(baModel && baModel!=n.modelEpoch)return;
 if(m.channel!=n.radioChannel||(m.macPhyIndex&15)!=(n.ticket.mac&255)||(m.macPhyIndex>>4)!=(n.ticket.phy&255))return;
 if(n.rxIngress!=UINT32_MAX)++n.rxIngress;
 size_t used=0;if(!ItlAwdl::sharedDataRx(wire,bytes,m,n.rx,sizeof(n.rx),used)){
  if(m.lengthValid && bytes>=48 && m.length<=bytes-48){
   const auto raw=static_cast<const uint8_t*>(wire);
   n.rxTcpTrace.append(raw+48,m.length,(raw[3]&IWM_RX_MPDU_MFLG2_PAD)?2:0,n.local,m,now,3,d.mifService.currentCompanionPort());
  }
  return;
 }
 if(n.rxNormalized!=UINT32_MAX)++n.rxNormalized;
 auto &lane=awdlListenerContextTrace.peerLane;
 if(!memcmp(n.rx+4,n.local,6) && lane.matches(n.ticket.serial,n.rx+10)){
  static_assert(offsetof(iwm_rx_mpdu_desc,sta_id_flags)==15,"API46 source station byte");
  if(!(m.status&IWM_RX_MPDU_RES_STATUS_SRC_STA_FOUND))++lane.rxNoStation;
  else if((static_cast<const uint8_t*>(wire)[15]&31)==IWM_AWDL_PEER_STA)++lane.rxMatched;
  else ++lane.rxOther;
 }
 if(!awdlNativeDiscoveryReady(true)||!d.open||!n.modelCurrent(uint32_t(com.sc_generation),now)){
  n.rxTcpTrace.append(n.rx,used,0,n.local,m,now,4,d.mifService.currentCompanionPort());return;
 }
 const auto peer=ItlAwdl::peerTableFind(n.peers,n.rx+10);
 const bool fresh=peer&&peer->hasSync&&peer->hasChannels&&(uint32_t(m.gp2-peer->lastSeenGp2)<=ItlAwdl::kPeerTimeoutUs ||
     uint32_t(peer->lastSeenGp2-m.gp2)<=RX_REORDER_BUF_TIMEOUT_MQ_USEC);
 const bool orderedOwner=lane.serial==n.ticket.serial && !memcmp(lane.address,n.rx+10,6) &&
     (lane.phase==lane.Ready || lane.phase==lane.Configuring);
 const bool continuity=!fresh && baModel && orderedOwner &&
     d.recentPublishedUnicast(n.rx+10,n.modelEpoch,now);
 const bool queued=d.receive(n.rx,used,now,n.modelEpoch,fresh || continuity,&m);
 const auto stage=queued ? (continuity?7:2) : ((!fresh && !continuity)?8:1);
 n.rxTcpTrace.append(n.rx,used,0,n.local,m,now,stage,d.mifService.currentCompanionPort());
 if(queued){
  const auto &packet=d.rx[(d.rxHead+d.rxCount-1)%d.RxCapacity];
  n.noteTransferPacket(packet.bytes,packet.length,true,now,&m,d.mifService.currentCompanionPort(),&d);
  getMainCommandGate()->commandWakeup(&awdlListenerContextTrace.control,false);
 }
}
// Software reorder expiry belongs to the BSD receive pump. A pending management
// TX or a busy radio must not postpone a gap timeout for data already in memory.
void ItlIwm::awdlSharedNativeExpireRxBa(uint64_t now){
 auto &n=awdlSharedNative;auto &lane=awdlListenerContextTrace.peerLane;auto &d=awdlNativeDiscovery;
 if(!lane.matches(n.ticket.serial,lane.address) || !n.modelCurrent(uint32_t(com.sc_generation),now) ||
    !n.peerReady(d,lane.address) || n.retuning)return;
 for(auto window:lane.rxBa){
  if(!window || !window->installed || !window->present)continue;
  if(!awdlSharedNativeCurrent(true))return;
  if(d.rxCount>=d.rxLimit())return;
  const unsigned oldHead=window->head,oldReleased=n.rxTcpTrace.expiryReleased;
  window->expire(now,uint64_t(RX_REORDER_BUF_TIMEOUT_MQ_USEC)*1000,
    [&](const uint8_t *w,unsigned len){
     ++n.rxTcpTrace.expiryReleased;
     awdlSharedNativeOrdered(w,len,ItlAwdl::decodeRawRx(w,len,true),window->modelEpoch);
    },d.rxLimit()-d.rxCount);
  if(window->head!=oldHead){
   ++n.rxTcpTrace.expiryRuns;
   n.rxTcpTrace.expiryMissing+=window->distance(oldHead,window->head)-(n.rxTcpTrace.expiryReleased-oldReleased);
  }
 }
}
bool ItlIwm::awdlSharedScanQuiet(){
 if(!getMainWorkLoop()->inGate()||dmaDetaching||itlSharedManagementTx||awdlListenerContextTrace.residency.blocked())return false;
 const auto &q=com.txq[2];
 if(!q.desc||!q.cmd||!com.sched_dma.vaddr||q.queued||q.cur>=IWM_TX_RING_COUNT||q.cur!=q.tail)return false;
 for(unsigned i=0;i<IWM_TX_RING_COUNT;++i)if(q.data[i].m||q.data[i].in||q.data[i].commandPending)return false;
 return true;
}
void ItlIwm::awdlSharedNativePublish(){
 auto c=getController();if(!c||!getMainWorkLoop()||!getMainWorkLoop()->inGate())return;
 const auto &n=awdlSharedNative;auto d=OSDictionary::withCapacity(16);if(!d)return;
 const auto &lane=awdlListenerContextTrace.peerLane;
 const char *laneKeys[]={"PeerQueuePhase","PeerQueueSetups","PeerQueueRemovals","PeerQueueSubmitted","PeerQueueCompleted","PeerAddbaRequests","PeerAddbaTid","PeerAddbaWindow","PeerAddbaSsn","PeerQueueDisabledSerial","PeerAddbaBeforeBinding","PeerRxMatched","PeerRxOther","PeerRxNoStation","PeerBaInstalled","PeerBaAnswersSubmitted","PeerBaAnswersAcked","PeerBaRemoved","PeerBaErrors","PeerBaMatchedMpdu","PeerBaOtherRequests","PeerBaEarlyAdopted","PeerBaLastFwStatus","PeerBaLastTxError","PeerBaFilterNarrow","PeerBaFilterChanges","TxBaPhase","TxBaRequests","TxBaAgreements","TxAmpduFirmwareMulti","TxAmpduFirmwareConfirmed","TxBaRetiredFrames","TxBaBitmapAcked","TxBaErrors","TxAmpduTcpConfirmed","TxAmpduQuicConfirmed","TxAmpduLastRate","TxAmpduFourConfirmed","TxAmpduRefillFrames","TxAmpduDeepConfirmed","TxAmpduOverEightConfirmed","TxAmpduTailResubmitted","TxAmpduTailBatches","TxAmpduSupplyLimit","TxTailMs","TxTailFirstSequence","TxTailSubmitted","TxTailMissing","TcpReplyReservations","TxAmpduRefillVisits","TxAmpduRefillWindowRefusals","TxQosSubmitted","TxQosSingleResponses","TxAmpduPairsSubmitted","RxIdleDelbaAcked","RxIdleDelbaForced","PeerQueueLastPolicyRetireReasons","PeerQueueEarlyRxSetups","RxMissingBaObserved","RxSetupRequiredSubmitted","RxSetupRequiredAcked","RxBaPeerDelba","RxBaReplaced","RxBaPendingExpired","RxBaPendingYielded"};
 const uint64_t laneValues[]={lane.phase,lane.setups,lane.removals,lane.submissions,lane.completions,lane.baRequests,lane.lastBaTid,lane.lastBaWindow,lane.lastBaSsn,lane.disabledSerial,lane.baBeforeBinding,lane.rxMatched,lane.rxOther,lane.rxNoStation,lane.baInstalled,lane.baAnswers,lane.baAcked,lane.baRemoved,lane.baErrors,lane.baMpdu,lane.baForeign,lane.baAdopted,lane.baLastFwStatus,lane.baLastTxError,lane.filter.narrow,lane.filter.changes,lane.txBa.phase,lane.txBaRequests,lane.txBaAgreements,lane.txBaMultis,lane.txBaBatches,lane.txBaFrames,lane.txBaAcked,lane.txBaErrors,lane.txBaTcpConfirmed,lane.txBaQuicConfirmed,lane.txBaLastRate,lane.txBaFourConfirmed,lane.txBaRefillFrames,lane.txBaDeepConfirmed,lane.txBaOverEightConfirmed,lane.txBaTailResubmitted,lane.txBaTailBatches,lane.txBa.supplyLimit(),lane.tailMs,lane.tailFirstSequence,lane.tailSubmitted,lane.tailMissing,n.replyReservations,lane.txBaRefillVisits,lane.txBaRefillWindowRefusals,lane.txBaQosSubmitted,lane.txBaQosSingles,lane.txBaPairsSubmitted,lane.idleDelbaAcked,lane.idleDelbaForced,lane.lastRetireReasons,lane.earlyRxSetups,lane.missingBaObserved,lane.setupRequiredSent,lane.setupRequiredAcked,lane.peerDelba,lane.replacedBa,lane.expiredBa,lane.yieldedBa};
 static_assert(sizeof(laneKeys)/sizeof(*laneKeys)==sizeof(laneValues)/sizeof(*laneValues),"peer queue fields");
 for(unsigned i=0;i<sizeof(laneKeys)/sizeof(*laneKeys);++i)if(auto value=OSNumber::withNumber(laneValues[i],64)){d->setObject(laneKeys[i],value);value->release();}
 const auto publishAggregate=[&](const char *key,uint64_t count){
  if(auto value=OSNumber::withNumber(count,64)){
   d->setObject(key,value);
   value->release();
  }
 };
 publishAggregate("WideTxTableMaxMcs",lane.txBa.wideTableMax);
 publishAggregate("WideTxCurrentMcs",n.transferRate.wideLimit?n.transferRate.wideMcs:0);
 publishAggregate("WideTxCurrentLimit",n.transferRate.wideLimit);
 publishAggregate("TxAmpduLiveRefills",lane.txBaLiveRefills);
 publishAggregate("TxAmpduSuppliedOver16",lane.txBaBeyond16);
 publishAggregate("TxAmpduSuppliedOver32",lane.txBaBeyond32);
 publishAggregate("TxAmpduReportedMembers",lane.txAggregateMembers);
 publishAggregate("TxAmpduMediaUs",lane.txAggregateMediaUs);
 publishAggregate("TxAmpduZeroMediaReports",lane.txZeroMediaReports);
 publishAggregate("TxAmpduZeroRateReports",lane.txZeroRateReports);
 publishAggregate("TxAmpduVht80TwoMembers",lane.txWideMembers);
 publishAggregate("TxAmpduVht80TwoMediaUs",lane.txWideMediaUs);
 static const char *const wideMcsKeys[]={
  "TxAmpduVht80TwoMcs0","TxAmpduVht80TwoMcs1","TxAmpduVht80TwoMcs2","TxAmpduVht80TwoMcs3","TxAmpduVht80TwoMcs4",
  "TxAmpduVht80TwoMcs5","TxAmpduVht80TwoMcs6","TxAmpduVht80TwoMcs7","TxAmpduVht80TwoMcs8","TxAmpduVht80TwoMcs9"
 };
 static_assert(nitems(wideMcsKeys)==nitems(lane.txWideMcsReports),"VHT MCS counters");
 for(unsigned i=0;i<nitems(wideMcsKeys);++i)publishAggregate(wideMcsKeys[i],lane.txWideMcsReports[i]);
 if(lane.baEventCount){
  if(auto events=OSData::withBytes(lane.baEvents,sizeof(lane.baEvents))){d->setObject("PeerBaEvents",events);events->release();}
  if(auto count=OSNumber::withNumber(lane.baEventCount,32)){d->setObject("PeerBaEventCount",count);count->release();}
 }
 if(lane.txBaBatches){if(auto proof=OSData::withBytes(lane.txBaLastProof,sizeof(lane.txBaLastProof))){d->setObject("TxAmpduLastBlockAck",proof);proof->release();}}
 if(lane.baRequests || lane.baBeforeBinding){
  if(auto address=OSData::withBytes(lane.lastBaPeer,6)){d->setObject("LastAddbaPeer",address);address->release();}
 }
 const auto &scan=awdlScanPlan;unsigned remaining=0,selected=0;
 for(unsigned ch=1;ch<256;++ch){remaining+=ItlAwdl::SharedScanPlan::contains(scan.remaining,ch);if(scan.accepts(ch))selected=ch;}
 const char *scanKeys[]={"ScanActive","ScanWaiting","ScanYield","ScanRemaining","ScanChannel","ScanUid","ScanSequence","ScanReceiveDeferrals","ScanUploadDeferrals"};
 const uint64_t scanValues[]={scan.active,scan.waiting,scan.yield,remaining,selected,awdlScanUid,scan.sequence,n.scanReceiveDeferrals,n.scanUploadDeferrals};
 for(unsigned i=0;i<nitems(scanValues);++i){auto v=OSNumber::withNumber(scanValues[i],64);if(v){d->setObject(scanKeys[i],v);v->release();}}
 const char *keys[]={"Active","Stopping","Epoch","DeadlineNs","RoleAccepted","RoleConfirmed","BSDOpened","ControlCompleted","ControlFailed","DataCompleted","DataFailed","RxIngress","RxNormalized","ModelEpoch","Frames","ColdSynFirstNs","ColdSynLastNs","SynWaitStarts","SynWaitReplies"};
 const uint64_t values[]={n.active,n.stopping,n.epoch,n.endNs,n.roleAccepted,n.confirmed(),n.bsdOpened,n.controlCompleted,n.controlFailed,n.dataCompleted,n.dataFailed,n.rxIngress,n.rxNormalized,n.modelEpoch,n.count,n.coldSynFirstNs,n.coldSynLastNs,n.synWaitStarts,n.synWaitReplies};
 static_assert(sizeof(keys)/sizeof(keys[0])==sizeof(values)/sizeof(values[0]),"native state fields");
 for(unsigned i=0;i<sizeof(values)/sizeof(values[0]);++i){auto v=OSNumber::withNumber(values[i],64);if(v){d->setObject(keys[i],v);v->release();}}
 const auto now=itlAwdlRocNowNs();
 ItlAwdl::SharedFollowerWindow root;
 if(n.currentFollower(now,root)){
  auto address=OSData::withBytes(root.tree.masterAddress,6);
  if(address){d->setObject("SyncRoot",address);address->release();}
  auto parent=OSData::withBytes(root.tree.syncAddress,6);
  if(parent){d->setObject("SyncParent",parent);parent->release();}
  auto slots=OSNumber::withNumber(uint32_t(root.slots),32);
  if(slots){d->setObject("RootCommonSlots",slots);slots->release();}
 }
 const auto &checks=n.retuneChecks;
 const auto usage=awdlListenerContextTrace.residency.windowUsage();
 const char *usageNames[]={"TcpUploadHolds","TcpPayloadProgress","TcpCreditWaits","TcpCreditAdmissions","RetuneKeptUploadBa","RetuneLastReturnReason","RetuneKeptProductive","AlignedUploadControls","TxVisits","BackloggedTxVisits","BackloggedWindowNs","BackloggedDataBusyNs","BackloggedAckBytes","BackloggedEndDepthSum","BackloggedNoDataVisits","BackloggedEndPendingVisits","BackloggedIdleTailNs","BackloggedControlOnlyVisits","BackloggedBulkVisits","ShortRefills","ShortRefillAcked","UploadCooldownResets","FeedbackRecoveries","ExtendedControlPlans","ShortTcpQosAcked","ShortTcpBaAcked","BulkStartRefusals","ResidentUploadFrames","ResidentUploadAckBytes","DataOnlyUploadAckBytes","PeerWindowFeedbackAcked","NoDataUploadChecked","NoDataUploadPeerPresent","NoDataUploadCommonOpen","ControlOnlyUploadChecked","ControlOnlyUploadEligible","RetuneMaskUnavailable","RetunePeerTimingMissing","RetuneInsufficientOverlap","RetuneChoiceChanged","RetuneQueueEmpty","RetuneMeasuredMoves","RetuneOverlapChannel","RetuneLocalSlotMask","RetuneHomeOverlapUs","RetuneCandidateOverlapUs","DiscoveryReturnNs","ReceiveFeedbackVisitsHeld","HeldVisitFeedbackAcked","ReceiveVisitsReserved","AdvertisedSlotMask","AdvertisedAwZeroGp2","WideTxRequested","WideTxRateReported","WideTxBaRateReported","WideTxFallback","WideTxPeerRxMap","WideTxTableChannel","WideTxPaused","WideTxWindowSamples","WideTxWindowFailures"};
 const uint64_t usageValues[]={n.tcpUploadHolds,n.tcpPayloadProgress,n.tcpCreditWaits,n.tcpCreditAdmissions,checks.keptUploadBa,uint32_t(checks.lastReturnReason),checks.keptProductive,n.alignedUploadControls,usage.visits,usage.backlogged,usage.windowNs,usage.busyNs,usage.ackedBytes,usage.endDepthSum,usage.emptyVisits,usage.endPending,usage.idleTailNs,usage.controlOnly,usage.bulkVisits,n.shortRefills,n.shortRefillAcked,n.uploadCooldownResets,n.feedbackRecoveries,n.extendedControlPlans,n.shortTcpQosAcked,n.shortTcpBaAcked,n.bulkStartRefusals,n.residentUploadFrames,n.residentUploadAckBytes,n.dataOnlyUploadAckBytes,n.feedbackAcked,usage.emptyUploadChecked,usage.emptyUploadPeerPresent,usage.emptyUploadCommonOpen,usage.controlUploadChecked,usage.controlUploadEligible,checks.maskUnavailable,checks.peerTimingMissing,checks.insufficientOverlap,checks.choiceChanged,checks.queueEmpty,checks.measuredMoves,checks.candidate,checks.candidateMask,checks.homeOverlapUs,checks.candidateOverlapUs,n.discoveryReturnNs,n.feedbackHolds,n.heldFeedbackAcked,n.receiveReservations,n.advertisedSlots,n.advertisedAwZeroGp2,n.htReceipts.wideRequested,n.htReceipts.wideReported,n.htReceipts.wideBaReported,n.htReceipts.wideFallback,n.transferHt.vhtRxMap,lane.txBa.wideTableChannel,!n.transferRate.wideMcs,n.transferRate.wideSamples,n.transferRate.wideFailures};
 static_assert(sizeof(usageNames)/sizeof(*usageNames)==sizeof(usageValues)/sizeof(*usageValues),"window counters");
 for(unsigned i=0;i<sizeof(usageValues)/sizeof(*usageValues);++i){
  if(auto v=OSNumber::withNumber(usageValues[i],64)){d->setObject(usageNames[i],v);v->release();}
 }
 auto master=OSNumber::withNumber(uint32_t(n.configuredMaster),32);
 if(master){d->setObject("ConfiguredMasterChannel",master);master->release();}
 if(auto v=OSNumber::withNumber(n.retainedQuic,32)){d->setObject("RetainedQuicFlow",v);v->release();}
 if(auto v=OSNumber::withNumber(n.evictedQuic,32)){d->setObject("EvictedQuicFlow",v);v->release();}
 if(auto v=OSNumber::withNumber(n.unknownShortTx,32)){d->setObject("UnknownShortTx",v);v->release();}
 auto acked=OSNumber::withNumber(n.ackedUnicast149Bytes,64);
 if(acked){d->setObject("AckedUnicast149Bytes",acked);acked->release();}
 auto width=OSNumber::withNumber(uint32_t(n.wide80?80:20),32);
 if(width){d->setObject("RadioWidthMHz",width);width->release();}
 d->setObject("Wide80Refused",n.wideRefused?kOSBooleanTrue:kOSBooleanFalse);
 if(auto value=OSNumber::withNumber(n.stableSlotFrames,32)){d->setObject("StableSlotSubmissions",value);value->release();}
 auto radio=OSNumber::withNumber(uint32_t(n.radioChannel),32);
 if(radio){d->setObject("RadioChannel",radio);radio->release();}
 if(n.active && n.systemManaged && n.epochHostNs && now>=n.epochHostNs){
  const auto gp2=n.epochGp2+uint32_t((now-n.epochHostNs)/1000);
  auto selectedChannel=OSNumber::withNumber(n.selectPeerChannel(awdlNativeDiscovery,gp2,now),32);
  if(selectedChannel){d->setObject("PeerSelectedChannel",selectedChannel);selectedChannel->release();}
  const auto candidate=n.selectTransferChannel(awdlNativeDiscovery,gp2,now);
  auto transferChannel=OSNumber::withNumber(candidate,32);
  if(ItlAwdl::nativeOperatingClass(candidate)){
   const auto &channel=com.sc_ic.ic_channels[candidate];
   if(auto v=OSNumber::withNumber(uint32_t(channel.ic_flags),32)){d->setObject("TransferCandidateFlags",v);v->release();}
   if(auto v=OSNumber::withNumber(uint32_t(channel.ic_freq),32)){d->setObject("TransferCandidateMHz",v);v->release();}
   d->setObject("TransferCandidatePassive",(channel.ic_flags&IEEE80211_CHAN_PASSIVE)?kOSBooleanTrue:kOSBooleanFalse);
   d->setObject("TransferCandidateMcc20",awdlMccPrimary20.has(candidate)?kOSBooleanTrue:kOSBooleanFalse);
  }
  if(transferChannel){d->setObject("TransferSelectedChannel",transferChannel);transferChannel->release();}
  if(auto value=OSNumber::withNumber(n.retuneChecks.policyChannel,32)){d->setObject("TransferPolicyChannel",value);value->release();}
  d->setObject("UploadHeldForDiscovery",n.heldUploadForDiscovery?kOSBooleanTrue:kOSBooleanFalse);
  const auto &price=n.transferFlows[n.transferFlowIndex].comparison;
  d->setObject("FirstUploadProbe",price.firstUploadProbe?kOSBooleanTrue:kOSBooleanFalse);
  if(auto value=OSNumber::withNumber(n.receiveServiceAtNs,64)){d->setObject("ReceiveServiceAtNs",value);value->release();}
  if(auto value=OSNumber::withNumber(unsigned(price.firstDecision),32)){d->setObject("FirstUploadProbeDecision",value);value->release();}
  const auto allowed=nativePeerTxChannels(this,now);
  const unsigned eligible=n.transferRecent(now)?n.selectPeerChannel(awdlNativeDiscovery,gp2,now,n.transferPeer,false,&allowed,0):0;
  if(auto value=OSNumber::withNumber(eligible,32)){d->setObject("TransferEligibleChannel",value);value->release();}
  if(auto mask=OSData::withBytes(allowed.bits,sizeof(allowed.bits))){d->setObject("TransferEligibleChannelMask",mask);mask->release();}
  auto last149=OSNumber::withNumber(n.alternateLastScheduleNs,64);
  if(last149){d->setObject("TransferAlternateLastScheduleNs",last149);last149->release();}
  auto lastRx149=OSNumber::withNumber(n.alternateLastRxNs,64);
  if(lastRx149){d->setObject("TransferAlternateLastRxNs",lastRx149);lastRx149->release();}
  const char *mcsKeys[]={"HtReportedMcs0","HtReportedMcs1","HtReportedMcs2","HtReportedMcs3",
                         "HtReportedMcs4","HtReportedMcs5","HtReportedMcs6","HtReportedMcs7"};
  for(unsigned i=0;i<8;++i){
   auto value=OSNumber::withNumber(n.htReceipts.mcs[i],32);
   if(value){d->setObject(mcsKeys[i],value);value->release();}
  }
  const auto &flow=n.transferFlows[n.transferFlowIndex];
  const auto &check=flow.comparison;
  const auto &trial=n.transferChannelTrial;
  const char *trialKeys[]={"TransferChannelTrialPhase","TransferChannel6Bytes","TransferChannel149Bytes","TransferTrialChannel","TransferTrialBytes","TransferTrialSampleStarted","TransferTrialBulkSubmitted","TransferTrialBulkAcked","TransferEarlyUpload","TransferPeerHtMcs","TransferPeerHtFresh","HtReportedOther","HtLastOtherRate","HtLastOtherQueue","HtAckMissing","TransferHtDisabled","TxBaTimeoutTu","TxBaAttempts","UploadHomeSampleBytes","UploadTrialSampleBytes","UploadMeasuredChannel","UploadSlowerChannel","UploadMeasuring","ReceiveRoundTripUs","ReceiveRoundTripBytes","BulkRxLastRateFlags","BulkRxHtFrames","BulkRxVhtFrames","BulkRxOtherRateFrames","BulkRxAmpduFrames","BulkRxHt40Frames","BulkRxVht80Frames","BulkRxVht80TwoStreamFrames"};
  const uint32_t trialValues[]={trial.phase,trial.bytes6,trial.alternate==149?trial.alternateBytes:0,trial.alternate,trial.alternateBytes,uint32_t(trial.sampleStartNs!=0),trial.bulkSubmissions,trial.bulkAcked,uint32_t(trial.earlyUpload),n.transferHt.mcs,uint32_t(n.transferRecent(now) && n.transferHt.fresh(n.ticket.generation,now)),n.htReceipts.other,n.htReceipts.lastOtherRate,n.htReceipts.lastOtherQueue,n.htReceipts.missed,uint32_t(n.transferRate.htDisabled),lane.txBa.timeoutTu,lane.txBa.attempts,check.homeBytes,check.trialBytes,check.trialChannel,check.slowerChannel,uint32_t(check.measuring),check.roundTripUs,check.roundTripBytes,flow.rxLastRate,flow.rxHt,flow.rxVht,flow.rxOtherRate,flow.rxAmpdu,flow.rxHt40,flow.rxVht80,flow.rxVht80Two};
  static_assert(sizeof(trialKeys)/sizeof(trialKeys[0])==sizeof(trialValues)/sizeof(trialValues[0]),"transfer field count");
  for(unsigned i=0;i<sizeof(trialValues)/sizeof(trialValues[0]);++i){
   auto value=OSNumber::withNumber(trialValues[i],32);
   if(value){d->setObject(trialKeys[i],value);value->release();}
  }
 }
  auto retuneStage=OSNumber::withNumber(uint32_t(n.retuneStage),32);
  if(retuneStage){d->setObject("RetuneStage",retuneStage);retuneStage->release();}
 unsigned timedPeers=0;
 for(unsigned i=0;i<n.peers.count;++i){const auto &p=n.peers.peers[i];timedPeers+=p.diagnosticId&&p.timing.consistent&&p.timing.streak>=2;}
 const char *proofKeys[]={"Generation","Dma","TicketSerial","Retired","AwWindowEvents","ControllerSubmitReturn","BootstrapSeeded","PeerModelCount","PeerNextId","PeerTimingConsistentCount","RecordsDropped","ControlSequence","HandoffNs","RoleAcceptedNs","SystemManaged"};
 const uint64_t proofValues[]={n.ticket.generation,n.ticket.dmaEpoch,n.ticket.serial,n.retired,n.awWindowEvents,n.submitStatus,n.bootstrapSeeded,n.peers.count,n.nextPeerId,timedPeers,n.recordsDropped,n.controlSequence,n.startNs,n.epochHostNs,n.systemManaged};
 for(unsigned i=0;i<sizeof(proofValues)/sizeof(proofValues[0]);++i){auto v=OSNumber::withNumber(proofValues[i],64);if(v){d->setObject(proofKeys[i],v);v->release();}}
 const char *exitKeys[]={"IdleMifAdvances","IdlePeerMifAdvances","StopReason","ResidencyExit","StopNs","ControlDeferrals","RetiredStartRefusals","PeerWindowMisses","LocalWindowMisses","DrainedData","TailAcked","TailRetry","StopStationReasons","StopStationFlags","StopStationMacPending","HomeBeaconRequests","HomeBeaconHeard","HomeBeaconTimeouts"};
 const uint64_t exitValues[]={n.idleMifAdvances,n.idlePeerMifAdvances,n.stopReason,uint32_t(n.residencyExit),n.stopNs,n.controlDeferrals,n.slotWaits,n.peerWindowMisses,n.localWindowMisses,n.drainedData,n.tailAcked,n.tailRetry,n.stopStationReasons,n.stopStationFlags,n.stopStationMacPending,n.homeBeacon.requests,n.homeBeacon.beacons,n.homeBeacon.timeouts};
 static_assert(sizeof(exitKeys)/sizeof(exitKeys[0])==sizeof(exitValues)/sizeof(exitValues[0]),"exit field count");
 for(unsigned i=0;i<sizeof(exitValues)/sizeof(exitValues[0]);++i){auto v=OSNumber::withNumber(exitValues[i],64);if(v){d->setObject(exitKeys[i],v);v->release();}}
 for(unsigned i=0;i<2;++i){
  const auto &s=i?n.startedWindow:n.requestWindow;
  if(!s.hostNs)continue;
  auto sample=OSDictionary::withCapacity(18);if(!sample)continue;
  const char *names[]={"HostNs","Gp2","Uid","ModelEpoch","DelayUs","LocalPhaseUs","PeerReady","LocalOpen","WindowPeer","PeerSyncGp2","PeerTxDelayUs","PeerAwSequence","PeerDownTu","Channel6Slots","Channel149Slots","TimingStreak","StartLeadUs","TimingReason","TimingGapUs","QueueDepth","QueueOffset","OfferedNs"};
  const uint64_t values[]={s.hostNs,s.gp2,s.uid,s.model,s.delayUs,s.phase,s.readyPeer,s.localOpen,s.windowPeer,s.syncGp2,s.delayAtPeerUs,s.awSequence,s.downTu,s.channel6Slots,s.channel149Slots,s.streak,s.leadUs,s.timingReason,s.timingGapUs,s.queueDepth,s.queueOffset,s.offeredNs};
  for(unsigned j=0;j<sizeof(values)/sizeof(values[0]);++j){auto v=OSNumber::withNumber(values[j],64);if(v){sample->setObject(names[j],v);v->release();}}
  auto mac=OSData::withBytes(s.destination,6);if(mac){sample->setObject("Destination",mac);mac->release();}
  const auto *peer=ItlAwdl::peerTableFind(awdlSharedNative.peers,s.destination);
  if(peer && peer->hasChannels && peer->channels.count==ItlAwdl::kChannelSequenceSlots){
   uint8_t channels[ItlAwdl::kChannelSequenceSlots],auxiliary[ItlAwdl::kChannelSequenceSlots];
   for(unsigned slot=0;slot<sizeof(channels);++slot){
    channels[slot]=peer->channels.entries[slot].channel;
    auxiliary[slot]=peer->channels.entries[slot].auxiliary;
   }
   auto aux=OSData::withBytes(auxiliary,sizeof(auxiliary));
   if(aux){sample->setObject("PeerChannelAuxiliary",aux);aux->release();}
   auto encoding=OSNumber::withNumber(uint32_t(peer->channels.encoding),32);
   if(encoding){sample->setObject("PeerChannelEncoding",encoding);encoding->release();}
   auto raw=OSData::withBytes(channels,sizeof(channels));
   if(raw){sample->setObject("PeerChannelsAtPublish",raw);raw->release();}
  }
  d->setObject(i?"StartedDataWindow":"RequestedDataWindow",sample);sample->release();
 }
 auto rows=OSArray::withCapacity(n.RecordCapacity);
 if(rows){for(unsigned i=0;i<n.count;++i){const auto &r=n.records[i];auto row=OSDictionary::withCapacity(13);if(!row)break;
   const char *names[]={"Kind","Bytes","Status","Error","Uid","SubmittedNs","CompletedNs","Slot","Reclaimed","InWindow","OfferedNs","WindowSelectedNs","AckRatePlcp","RequestedRateCode","CompletionAck","SparseQuic","RadioChannel"};
   const uint64_t v[]={r.kind,r.bytes,r.status,r.error,r.uid,r.submittedNs,r.completedNs,r.slot,r.reclaimed,r.inWindow,r.offeredNs,r.windowNs,r.requestedRate<256?uint64_t(r.requestedRate):0,r.requestedRate,r.completionAck,r.sparseQuic,r.channel};
   static_assert(sizeof(names)/sizeof(names[0])==sizeof(v)/sizeof(v[0]),"record fields");
   for(unsigned j=0;j<sizeof(v)/sizeof(v[0]);++j){auto value=OSNumber::withNumber(v[j],64);if(value){row->setObject(names[j],value);value->release();}}
   auto raw=OSData::withBytes(r.wire,r.bytes);if(raw){row->setObject("Frame",raw);raw->release();}auto response=OSData::withBytes(r.response,r.responseBytes);if(response){row->setObject("Response",response);response->release();}rows->setObject(row);row->release();}
  d->setObject("Records",rows);rows->release();}
 if(auto clocks=OSArray::withCapacity(n.ControlClockCapacity)){
  for(const auto &snapshot:n.controlClocks){
   if(!snapshot.submittedNs)continue;
   const auto size=offsetof(ItlAwdl::SharedNativeDiscovery::ControlClocks,peers);
   if(auto raw=OSData::withBytes(&snapshot,size+snapshot.count*sizeof(snapshot.peers[0]))){
    clocks->setObject(raw);raw->release();
   }
  }
  d->setObject("ControlPeerClocks",clocks);clocks->release();
 }
 const auto &rx=n.rxTcpTrace;
 publishAggregate("HomeBeaconFollowups",n.homeBeacon.followups);
 publishAggregate("HomeProbeRetries",n.homeBeacon.probeRetries);
 publishAggregate("HomeProbeErrors",n.homeBeacon.probeErrors);
 publishAggregate("HomeBeaconEarly",n.homeBeacon.early);
 publishAggregate("HomeBeaconRearmed",n.homeBeacon.rearmed);
 publishAggregate("BulkRefusedWaitNs",n.refusedWaitNs);
 publishAggregate("BulkRefusedCancelled",n.refusedBeforeStart);
 publishAggregate("BulkRefusedControl",n.refusedControl);
 publishAggregate("RxBaExpiryRuns",rx.expiryRuns);
 publishAggregate("RxBaExpiryMissing",rx.expiryMissing);
 if(auto count=OSNumber::withNumber(rx.expiryReleased,32)){d->setObject("RxBaExpiryReleased",count);count->release();}
 if(n.synSubmitted){
  const auto bytes=sizeof(n.synHeaders[0])*MIN(n.synSubmitted,n.SynHistory);
  if(auto raw=OSData::withBytes(n.synHeaders,unsigned(bytes))){
   d->setObject("SubmittedSynHeaders",raw);raw->release();
  }
 }
 if(rx.gapTotal){
  const auto bytes=sizeof(rx.gaps[0])*MIN(rx.gapTotal,rx.GapCapacity);
  if(auto raw=OSData::withBytes(rx.gaps,unsigned(bytes))){d->setObject("RxTcpGapEdges",raw);raw->release();}
 }
 if(rx.exceptionTotal){
  const unsigned bytes=sizeof(rx.exceptions[0])*MIN(rx.exceptionTotal,rx.ExceptionCapacity);
  if(auto raw=OSData::withBytes(rx.exceptions,bytes)){d->setObject("RxTcpTimingExceptions",raw);raw->release();}
  if(auto count=OSNumber::withNumber(rx.exceptionTotal,32)){d->setObject("RxTcpTimingExceptionTotal",count);count->release();}
 }
 if(rx.total){
  const auto bytes=sizeof(rx.rows[0])*MIN(rx.total,rx.Capacity);
  auto raw=OSData::withBytes(rx.rows,unsigned(bytes));
  auto total=OSNumber::withNumber(rx.total,32);
  if(raw&&total){d->setObject("RxTcpTrace",raw);d->setObject("RxTcpTraceTotal",total);}
  if(raw)raw->release();if(total)total->release();
 }
 c->setProperty("AWDLSharedNativeDiscovery",d);d->release();
}
void ItlIwm::awdlScanPublish(){
 if(!getMainWorkLoop()||!getMainWorkLoop()->inGate()||!getController())return;
 auto d=OSDictionary::withCapacity(16);if(!d)return;
 const auto &s=awdlScanPlan;unsigned remaining=0,channel=0;
 for(unsigned ch=1;ch<256;++ch){remaining+=ItlAwdl::SharedScanPlan::contains(s.remaining,ch);if(s.accepts(ch))channel=ch;}
 const char *keys[]={"Generation","Active","Submitted","Waiting","Yield","Remaining","Channel","RequestedUid","ReceivedUid","Status","Notifications","UidMismatches","Sequence","StationFlags"};
 const uint64_t values[]={uint32_t(com.sc_generation),s.active,s.submitted,s.waiting,s.yield,remaining,channel,
  awdlScanUid,awdlScanLastReceivedUid,awdlScanLastStatus,awdlScanNotifications,awdlScanUidMismatches,s.sequence,uint32_t(com.sc_flags)};
 for(unsigned i=0;i<14;++i){auto n=OSNumber::withNumber(values[i],64);if(n){d->setObject(keys[i],n);n->release();}}
 getController()->setProperty("AWDLScanState",d);d->release();
}
#endif
