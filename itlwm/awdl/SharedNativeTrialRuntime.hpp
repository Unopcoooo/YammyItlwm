// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#ifdef AIRPORT_VTD
#include "PeerMulticastWindow.hpp"
#include "EngineState.hpp"
// The next session resets the live counters. Keep the last completed exit on the
// controller so a later sampler can distinguish a radio failure from an explicit stop.
__attribute__((noinline)) static void publishNativeLastStop(ItlIwm *h,IORegistryEntry *controller){
 const auto &n=h->awdlSharedNative;
 const auto &trace=h->awdlListenerContextTrace;
 const auto &management=trace.management;
 const auto &residency=trace.residency;
 const auto *visit=residency.count?&residency.events[residency.count-1]:nullptr;
 const char *const keys[]={"Epoch","StopNs","StopReason","Channel","RetuneStage","StopStationReasons","StopStationFlags","PeerFailures",
                          "StartNs","DeadlineNs","ClockAnchorNs","ParamsPrepared","RoleAccepted","RoleConfirmed","BSDOpened",
                          "DiscoveryEpoch","RxAddressedGroup","RxAddressedLocal","ColdSynFirstNs","ColdSynLastNs",
                          "TailAcked","TailRetry","FailedQueue","FailedStatus","FailedError","FailedIndex",
                          "ControlSubmitted","ControlCompleted","ControlFailed","LastControlWindowMiss","LastMgmtError",
                          "LastMgmtSubmittedNs","LastResidencyUid","LastResidencyBlocked","ResidencyExit",
                          "FailedTxSubmittedNs","FailedTxCompletedNs","FailedTxFlushNs","FailedTxUid","FailedTxResponseBytes","FailedTxProofFlags",
                          "LastResidencyStartNs","LastResidencyEndNs","LastResidencyEnds","LastResidencyEndWhilePending"};
 const uint64_t values[]={n.epoch,n.stopNs,n.stopReason,n.radioChannel,unsigned(n.retuneStage),
                          n.stopStationReasons,n.stopStationFlags,h->awdlNativeDiscovery.peerFailures,
                          n.startNs,n.endNs,n.epochHostNs,n.paramsPrepared,n.roleAccepted,n.confirmed(),n.bsdOpened,
                          h->awdlNativeDiscovery.epoch,h->awdlNativeDiscovery.rxAddressedGroup,h->awdlNativeDiscovery.rxAddressedLocal,
                          n.coldSynFirstNs,n.coldSynLastNs,n.tailAcked,n.tailRetry,n.failedQueue,n.failedStatus,n.failedError,n.failedIndex,
                          n.schedule.submitted,n.controlCompleted,n.controlFailed,n.windowMiss,management.error,
                          management.submittedNs,residency.count?residency.uid():0,residency.blocked(),unsigned(n.residencyExit),
                          n.failedTxProof.submittedNs,n.failedTxProof.completedNs,n.failedTxProof.flushNs,n.failedTxProof.uid,
                          n.failedTxProof.responseBytes,n.failedTxProof.flags,visit?visit->startNs:0,visit?visit->endNs:0,
                          visit?visit->ends:0,visit?visit->endWhilePending:0};
 static_assert(sizeof(keys)/sizeof(keys[0])==sizeof(values)/sizeof(values[0]),"AWDL stop fields");
 auto record=OSDictionary::withCapacity(sizeof(keys)/sizeof(keys[0]));
 if(!record)return;
 for(unsigned i=0;i<sizeof(values)/sizeof(values[0]);++i){
  auto value=OSNumber::withNumber(values[i],64);
  const bool added=value && record->setObject(keys[i],value);
  if(value)value->release();
  if(!added){record->release();return;}
 }
 // Later idle lease expirations must not overwrite the cold-start evidence.
 if(n.epoch==1)controller->setProperty("AWDLSharedNativeFirstStop",record);
 if(n.epoch==2)controller->setProperty("AWDLSharedNativeSecondStop",record);
 controller->setProperty("AWDLSharedNativeLastStop",record);
 record->release();
}
static ItlAwdl::NativeChannelMask nativePeerTxChannels(ItlIwm *h,uint64_t now){
 auto &n=h->awdlSharedNative;
 ItlAwdl::NativeChannelMask allowed;
 const auto *peer=ItlAwdl::peerTableFind(n.peers,n.transferPeer);
 if(peer && n.transferRecent(now))for(unsigned i=0;i<peer->channels.count;++i){
  const auto ch=peer->channels.entries[i].channel;
  if(ch && !allowed.has(ch))allowed.set(ch,ItlSharedManagementTx::transmitAllowed(h,ch,false,ch!=6));
 }
 return allowed;
}
__attribute__((noinline)) static unsigned nativeTransferChoice(ItlIwm *h,ItlAwdl::SharedNativeDiscovery &n,const ItlAwdl::NativeDiscoverySession &d,uint32_t gp2,uint64_t now){
 n.heldUploadForDiscovery=false;
 n.retuneChecks.returnReason=ItlAwdl::SharedNativeDiscovery::RetuneChecks::ReturnReason::None;
 const bool wideDiscovery=n.preferWideDiscovery && h->awdlWidePhyFailedGeneration!=n.ticket.generation &&
                          ItlSharedManagementTx::wideAllowed(h,149);
 const bool wideHome=n.radioChannel==149 && n.preferWideDiscovery;
 const bool lostWidth=n.wide80 && (wideHome?!wideDiscovery:!ItlSharedManagementTx::wideAllowed(h,n.radioChannel));
 unsigned channel;
 if(lostWidth){
  channel=wideDiscovery?149:6;
  n.retuneChecks.returnReason=ItlAwdl::SharedNativeDiscovery::RetuneChecks::ReturnReason::WidthLost;
 }
 else{
  const auto allowed=nativePeerTxChannels(h,now);
  channel=wideDiscovery?n.wideTransferChannel(d,gp2,now,allowed):n.retuneTransferChannel(d,gp2,now,&allowed);
 }
 n.retuneChecks.policyChannel=uint8_t(channel);
 return channel;
}
bool ItlListenerContextTransport::nativeControlFrame(unsigned kind,uint32_t gp2,uint64_t before,uint64_t now,ItlAwdl::SelfControlEvidence &proof){
 auto &n=h->awdlSharedNative;auto &d=h->awdlNativeDiscovery;
 n.frameBytes=0;n.preparedServiceRevision=0;
 if(!h->awdlSharedNativeRoleReady()||now<before||now-before>2000000ULL)return false;
 ItlAwdl::SelfControlInput input;memcpy(input.source,n.local,6);input.subtype=uint8_t(kind);
 input.sequence=n.controlSequence;input.generation=input.currentGeneration=generation();
 input.epochAwSequence=n.clockAwBase;input.epochGp2=n.epochGp2;input.nowGp2=gp2;input.epochHostNs=n.epochHostNs;input.nowHostNs=now;input.leaseEndNs=n.endNs;
 ItlAwdl::SharedFollowerWindow root;
 if(n.follower(gp2,root))input.follower=&root;
 input.configuredMaster=n.configuredMaster;input.radioChannel=n.radioChannel;input.wide80=n.wide80;
 uint16_t idle=0;
 if(n.systemManaged && !ItlSharedNativeVisitMask(n.owner,n.radioChannel,input.availableSlots,&idle)){n.windowMiss=true;return false;}
 if(idle && n.sparseReceiveCurrent(now)){
  const uint32_t zero=input.follower?root.boundary-(root.aw/ItlAwdl::NativeSyncProfile::presence)*ItlAwdl::NativeSyncProfile::periodUs:
      n.epochGp2-(n.clockAwBase/ItlAwdl::NativeSyncProfile::presence)*ItlAwdl::NativeSyncProfile::periodUs;
  input.availableSlots|=n.extraReceiveSlot(idle,zero,gp2,now);
 }
 input.receiveValidation=n.extendedScope();
 input.advertisementPeriod=n.schedule.psfPeriodTu;
 if(h->awdlNativeElectionMetricValid)input.selfMetric=h->awdlNativeElectionMetricRequested;
 const auto caps=listenerRxCaps(n.radioChannel,n.wide80);
 if(!ItlAwdl::buildSelfControlAdvertisement(input,n.frame,sizeof(n.frame),n.frameBytes,proof)||
    !ItlAwdl::appendNativeLinkAdvertisement(n.frame,sizeof(n.frame),n.frameBytes,n.radioChannel,ItlAwdl::NativeLinkMode::SharedListener,listenerHt40(n.radioChannel,n.wide80),caps))return false;
 auto &service=d.open?d.mifService:n.pendingService;
 if((kind==0||kind==3) && (!d.open||d.matches(n.owner,n.epoch,generation(),now)) && n.serviceSnapshot.size){
  auto &snapshot=n.serviceSnapshot;
  if(service.revision!=snapshot.revision){n.windowMiss=true;return false;}
  const auto base=n.frameBytes;n.frameBytes=snapshot.take(n.frame,n.frameBytes,sizeof(n.frame),n.epoch,generation(),now,true);
  if(n.frameBytes==base){
   if(snapshot.revision!=ItlAwdl::currentOobRevision())service.size=0;
   n.windowMiss=true;return false;
  }
  n.preparedServiceRevision=n.serviceSnapshot.revision;
 }
 return true;
}
void ItlListenerContextTransport::publishNativeAwWindow(uint32_t gp2){
 auto &n=h->awdlSharedNative;
 const auto &e=h->awdlListenerContextTrace.residency;
 if(n.advertisedDelay(gp2)||!ItlAwdl::gEngine.availabilityWindowEvent||!e.mayTransmit(n.ticket,gp2,false))return;
 uint32_t start=0;uint16_t number=0;
 ItlAwdl::SharedFollowerWindow root;
 if(n.systemManaged || n.follower(gp2,root)){
  if(n.systemManaged)n.advertisedWindow(gp2,start,number);
  else{start=root.boundary;number=root.aw;}
  if(n.awWindow.initialized&&n.awWindow.number==number)return;
  if(n.systemManaged && !ItlSharedNativeWindowMatches(n.owner,number,n.radioChannel))return;
  n.awWindow.initialized=true;n.awWindow.number=number;
  n.awWindow.lastSlot=(gp2-n.epochGp2)/ItlAwdl::NativeSyncProfile::periodUs;
 }else if(!n.awWindow.observe(n.epochGp2,gp2,start,number))return;
 ItlAwdl::gEngine.availabilityWindowEvent(ItlAwdl::gEngine.availabilityWindowContext,true,start,number,n.radioChannel,n.wide80);
 if(n.systemManaged)n.awWindow.published(number,n.radioChannel,itlAwdlRocNowNs());
 ++n.awWindowEvents;
}
void ItlListenerContextTransport::noteNativeReceiveGrant(uint64_t plannedAt){
 auto &n=h->awdlSharedNative;auto &lease=h->awdlListenerContextTrace.residency;
 if(!n.receiveGrantCurrent(h->awdlNativeDiscovery,lease,plannedAt))return;
 const auto &visit=lease.events[lease.count-1];
 uint16_t mask=0,idle=0;
 if(ItlSharedNativeVisitMask(n.owner,n.radioChannel,mask,&idle))
  n.noteExtraReceiveGrant(idle & ~mask,visit.startGp2,visit.startNs);
}
void ItlListenerContextTransport::accountNativeReceipt(unsigned kind,const ItlP2p::SharedManagementTx &receipt,bool completed,ItlP2p::SharedManagementTx::AckResult ack){
 using Ack=ItlP2p::SharedManagementTx::AckResult;
 auto &n=h->awdlSharedNative;auto &d=h->awdlNativeDiscovery;const bool data=kind==8;
 auto &trial=n.transferChannelTrial;
 if(data && n.lastSubmitted && trial.phase==decltype(n.transferChannelTrial)::Measuring &&
    trial.outbound && trial.quic && trial.alternate==n.radioChannel &&
    !memcmp(n.claimedTx.bytes,n.transferPeer,6) && n.quicPayload(n.claimedTx.bytes,n.claimedTx.length)>=1024 &&
    !(n.claimedTx.bytes[62]&0x80) && n.quicPorts(n.claimedTx.bytes,false)==trial.ports){
  ++trial.bulkSubmissions;
  if(completed && ack==Ack::Acked)++trial.bulkAcked;
 }
 if(completed && ack==Ack::Acked){
  const auto ackAt=itlAwdlRocNowNs();
  auto &lease=h->awdlListenerContextTrace.residency;
  if(data && receipt.residentFeedback)++n.feedbackAcked;
  if(data && receipt.residentUpload)n.residentUploadAckBytes+=n.claimedTx.length;
  if(data && lease.count && lease.uid()==receipt.residencyUid){
   auto &visit=lease.events[lease.count-1];
   if(receipt.submittedNs>=visit.startNs && visit.dataSubmissions){
    visit.dataAckBytes+=n.claimedTx.length;
    if(receipt.owner.queue==IWM_AWDL_AGG_QUEUE && n.frameBytes<1024 && n.claimedTx.bytes[20]==6){
     ++n.shortTcpQosAcked;
     if(receipt.baCompletion())++n.shortTcpBaAcked;
    }
    if(n.uploadBulkRetryNs && n.uploadWindowPacket(n.claimedTx,ackAt))
     n.bulkUploadAcked(ItlP2p::ListenerTimeEvent::read(visit.add+28),receipt.submittedNs);
    else if(n.uploadBulkRetryNs && n.receiveFeedback(n.claimedTx,ackAt,true))
     n.bulkFeedbackAcked(ItlP2p::ListenerTimeEvent::read(visit.add+28),receipt.submittedNs);
    if(visit.startNs && n.feedbackHoldStartNs==visit.startNs && n.receiveFeedback(n.claimedTx,receipt.submittedNs))
     ++n.heldFeedbackAcked;
    if(receipt.residentUpload && !visit.controlSubmitted)n.dataOnlyUploadAckBytes+=n.claimedTx.length;
   }
  }
  if(n.radioChannel==149 && !(n.claimedTx.bytes[0]&1))n.ackedUnicast149Bytes+=n.claimedTx.length;
  if(!d.rxAddressedLocal)n.noteColdSynAck(n.claimedTx,ackAt);
  d.sharedUnicastObserved(n.claimedTx.bytes,n.modelEpoch,ackAt);
  n.noteUploadAck(n.claimedTx,ackAt,&d);
 }
 if(ack!=Ack::None && (n.frameBytes>=1024 || receipt.owner.queue==IWM_AWDL_AGG_QUEUE) && n.transferRate.channel==n.radioChannel &&
    n.transferRecent(itlAwdlRocNowNs()) && !memcmp(n.frame+4,n.transferPeer,6)){
  if(ItlAwdl::listenerSisoHt(receipt.requestedRate)){
   if(completed && ack==Ack::Acked){
    const auto packet=reinterpret_cast<const iwm_rx_packet*>(receipt.response);
    const auto reply=reinterpret_cast<const iwm_tx_resp*>(packet->data);
    const auto actual=ItlAwdl::listenerPhyRate((receipt.baCompletion() || receipt.prefixRetired)?receipt.aggregateRate:le32toh(reply->initial_rate));
    const bool wide=ItlAwdl::listenerVht80Two(actual);
    if(wide){
     ++n.htReceipts.wideReported;
     if(receipt.baCompletion())++n.htReceipts.wideBaReported;
    }else if(ItlAwdl::listenerSisoHt(actual))++n.htReceipts.mcs[actual&7];
    else if((!receipt.baCompletion() && !receipt.prefixRetired) || receipt.aggregateRate){
     ++n.htReceipts.other;n.htReceipts.lastOtherRate=actual;n.htReceipts.lastOtherQueue=receipt.owner.queue;
    }
    if(receipt.requestedVhtMcs && actual && (!wide || (actual&15u)!=receipt.requestedVhtMcs))++n.htReceipts.wideFallback;
    if(receipt.owner.queue==IWM_AWDL_AGG_QUEUE && actual)
     n.transferRate.wideReceipt(receipt.requestedVhtMcs,actual);
    if(!receipt.requestedVhtMcs && actual)
     n.transferRate.htReceipt(receipt.requestedRate,actual);
   }else if(ack==Ack::Missing && !receipt.prefixRetired && receipt.residencyCompletion && !receipt.residencyRevoked){
    // A cumulative SCD retirement has no per-frame radio status for earlier descriptors.
    ++n.htReceipts.missed;
    if(receipt.owner.queue==IWM_AWDL_AGG_QUEUE)n.transferRate.wideReceipt(receipt.requestedVhtMcs,0);
    if(!receipt.requestedVhtMcs)n.transferRate.sampleHt(false);
   }else if(ack==Ack::DirectDone || ack==Ack::UnsupportedTid)n.transferRate.htDisabled=true;
  }else if(n.transferRate.plcp()==receipt.requestedRate){
   if(ack==Ack::DirectDone || ack==Ack::UnsupportedTid)n.transferRate.unsupported=true;
  else if(completed && ack==Ack::Acked)n.transferRate.sample(true);
  else if(ack==Ack::Missing && receipt.residencyCompletion && !receipt.residencyRevoked)n.transferRate.sample(false);
  }
 }
 if(data&&n.lastSubmitted){
  ++d.submitted;
  if(!(n.frame[4]&1)){
   if(d.peerSubmitted<16)d.peerTxResults[d.peerSubmitted]=uint64_t(n.frameBytes)<<32 |
    (uint64_t(receipt.owner.index)<<48) | receipt.status | (uint64_t(receipt.reclaimed!=0)<<63);
   if(receipt.submittedNs>=n.claimedTx.at){
    const auto waited=receipt.submittedNs-n.claimedTx.at;
    if(waited>d.maxPeerTxQueueNs)d.maxPeerTxQueueNs=waited;
   }
   const int peer=d.peerIndex(n.claimedTx.bytes);
   if(peer>=0)n.lastTcpFlow[peer]=n.tcpFlow(n.claimedTx);
   ++d.peerSubmitted;
   if(completed && (receipt.status&IWM_TX_STATUS_MSK)==IWM_TX_STATUS_SUCCESS)++d.peerCompleted;
  }
 }
 n.recorded(n.frame,n.frameBytes,kind,receipt,completed?ack:Ack::None);
}
bool ItlListenerContextTransport::nativeSend(unsigned kind){
 static_assert(IWM_TX_STATUS_FAIL_FIFO_FLUSHED==0x8e,"legacy TX completion status ABI");
 auto &n=h->awdlSharedNative;auto &d=h->awdlNativeDiscovery;auto &e=h->awdlListenerContextTrace.residency;
 auto &service=d.open?d.mifService:n.pendingService;
 const bool data=kind==8;n.windowMiss=n.lastSubmitted=n.retryAfterEnd=n.retryAckMiss=false;
 // Only yield before publication while the current station update or scan can finish.
 auto stationBusy=[&](){
  bool pending=false;
  const auto reasons=stationReasons(&pending);
  return (reasons==64 || (pending && (reasons==256 || reasons==(256|64)))) && h->awdlSharedNativeCurrent(true);
 };
 if(!h->awdlSharedNativeRoleReady()||!stationCurrent()){n.windowMiss=stationBusy();return false;}
 if(!data){
  if(!retireResidency())return false;
  // Waiting for firmware END releases the gate. A scan may now own the radio,
  // even when stationCurrent() was true before the wait.
  if(h->awdlScanPlan.yield || stationBusy()){n.windowMiss=true;++n.controlDeferrals;return false;}
  if(!roomResidency())return false;
  // The prior RX residency can consume the entire planning horizon.
  {
   const auto delay=n.uploadControlDelayUs(d,itlAwdlRocNowNs(),e.lastTxStartDelayUs(),kind);
   if(delay){
    uint64_t deadline;clock_interval_to_deadline(delay,kMicrosecondScale,&deadline);
    const auto wake=h->getMainCommandGate()->commandSleep(&h->awdlListenerContextTrace.control,deadline,THREAD_UNINT);
    n.windowMiss=wake==THREAD_TIMED_OUT || wake==THREAD_AWAKENED;
    if(n.windowMiss)++n.alignedUploadControls;
    return false;
   }
  }
 }
 if(data && (!e.count || !e.eventSubmissionCurrent(e.uid(),2))){
  if(e.count && e.same(n.ticket) && !itlSharedManagementTx && queueIdle()){
   const auto &last=e.events[e.count-1];
   n.windowMiss=ItlP2p::ListenerTimeEvent::read(last.add+8)==9 && last.phase==ItlP2p::ListenerTimeEvent::Ended && last.ends==1;
  }
  return false;
 }
 if(!h->iwm_nic_lock(&h->com))return false;
 auto gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
 auto before=itlAwdlRocNowNs();ItlAwdl::SelfControlEvidence proof;
 if(!data){
  const auto fresh=itlAwdlRocNowNs();
  if(fresh>=n.endNs || n.endNs-fresh<ItlAwdl::kSelfControlHorizonNs){n.windowMiss=true;++n.controlDeferrals;return false;}
  kind=n.schedule.due(generation(),fresh,true);
  if(kind==ItlAwdl::BoundedControlSchedule::None){n.windowMiss=true;++n.controlDeferrals;return false;}
  n.serviceSnapshot=service;
  if(!nativeControlFrame(kind,gp2,before,before,proof)){if(stationBusy())n.windowMiss=true;return false;}
 }
 const size_t prepared=n.frameBytes;
 // Reading scheduler SRAM for every BSD packet consumes the active TX window.
 // A control frame opens the same TX residency that queued data can reuse.
 static_assert(ItlP2p::ListenerTimeEvent::GuardUs>=ItlIbss::kListenerBulkLifetimeUs,"control tail budget");
 bool extended=false;
 const bool bulkControl=!data && n.controlBulkVisitFits(d,gp2,before,e.lastTxStartDelayUs(),&extended);
 if(extended)++n.extendedControlPlans;
 uint32_t peerRemaining=0;
 const bool singleInShortGrant=data && h->awdlListenerContextTrace.peerLane.txBa.ready(before) &&
    !h->com.txq[IWM_AWDL_AGG_QUEUE].queued && n.aggregateTxPacket(n.claimedTx,before) &&
    n.dataWindowCurrent(gp2,before,&peerRemaining,&d) &&
    e.singleTxOnly(n.ticket,gp2,peerRemaining,ItlIbss::kListenerTxLifetimeUs,ItlIbss::kListenerBulkLifetimeUs);
 if(!prepareControl(n.frame,n.frameBytes,!data,singleInShortGrant)||(!data&&!acquireResidency(gp2,bulkControl))){
  const bool stalePermission=h->awdlListenerContextTrace.management.error==ItlP2p::SharedManagementTx::ChannelDenied && permissionInvalidated();
  releaseControl();
  if(stalePermission && !itlSharedManagementTx && queueIdle()){n.windowMiss=true;return false;}
  if(!itlSharedManagementTx && retireResidency() && e.count && queueIdle()){
   const auto &visit=e.events[e.count-1];
   if(!data && visit.requestedNs<before && visit.phase==ItlP2p::ListenerTimeEvent::Ended &&
      visit.uidKnown && visit.ends==1 && !e.blocked() && stationBusy()){
    n.windowMiss=true;++n.controlDeferrals;return false;
   }
   if(!data && e.retiredScanTx(before) && h->awdlSharedNativeCurrent(true)){
    n.windowMiss=true;return false;
   }
   // START and END can both arrive before the waiter re-enters the gate.
   if(!data && e.same(n.ticket) && e.retiredLateTx(before) &&
      stationCurrent() && h->awdlSharedNativeRoleReady()){
    e.events[e.count-1].recovered=5;n.windowMiss=true;++n.controlDeferrals;return false;
   }
   if(e.retiredStartRefusal() && nativeStationCurrent(n.endNs)){
    const auto &visit=e.events[e.count-1];
    if(bulkControl && visit.requestedNs>=before && ItlP2p::ListenerTimeEvent::read(visit.add+28)==ItlP2p::ListenerTimeEvent::BulkTxTu)
     n.recordBulkRefusal(itlAwdlRocNowNs(),visit,true);
    e.events[e.count-1].recovered=2;n.windowMiss=true;
   }
  }
  return false;
 }
 if(bulkControl)noteNativeReceiveGrant(before);
 before=itlAwdlRocNowNs();if(!h->iwm_nic_lock(&h->com)){releaseControl();return false;}
 gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);const auto now=itlAwdlRocNowNs();
 if(!data && h->awdlSharedNativeRoleReady() && stationCurrent() && e.mayTransmit(n.ticket,gp2,false) &&
    now<n.endNs && n.endNs-now<ItlAwdl::kSelfControlHorizonNs){
  n.windowMiss=true;++n.controlDeferrals;releaseControl();return false;
 }
 if(h->awdlSharedNativeRoleReady() && stationCurrent() && !e.mayTransmit(n.ticket,gp2,false)){
  // START can arrive with too little TX time left before the firmware guard.
  const bool lateControl=!data && e.same(n.ticket) && e.inDedicatedTxGrant(gp2);
  if(data || lateControl){
   releaseControl();
   n.windowMiss=data || (!itlSharedManagementTx && queueIdle());
   if(data && e.count)e.events[e.count-1].uploadSubmitError=2; // Grant expired before starting TX.
   if(lateControl && n.windowMiss)++n.controlDeferrals;
   return false;
  }
 }
 if(!data && h->awdlSharedNativeRoleReady() && stationCurrent() && e.mayTransmit(n.ticket,gp2,false) &&
    n.schedule.due(generation(),now,true)!=kind){
  n.windowMiss=true;++n.controlDeferrals;releaseControl();return false;
 }
 if(!h->awdlSharedNativeRoleReady()||!stationCurrent()||!e.mayTransmit(n.ticket,gp2,false)){
  if(stationBusy())n.windowMiss=true;
  releaseControl();return false;
 }
 if(!data){
  if(now<before || now-before>2000000ULL){
   n.windowMiss=true;++n.controlDeferrals;releaseControl();return false;
  }
  if(!nativeControlFrame(kind,gp2,before,now,proof)){
   if(stationBusy())n.windowMiss=true;
   releaseControl();return false;
  }
  if(n.frameBytes!=prepared){
   n.windowMiss=true;++n.controlDeferrals;releaseControl();return false;
  }
  if(!n.schedule.publish(ItlAwdl::BoundedControlSchedule::Kind(kind),generation(),now,proof.downCounterTu)){
   releaseControl();return false;
  }
 }
 if(data){
  if(!n.dataWindowCurrent(gp2,now,nullptr,&h->awdlNativeDiscovery)){
   if(e.count)e.events[e.count-1].uploadSubmitError=1; // Revalidation before building a descriptor.
   n.windowMiss=true;n.dataPrepared=false;releaseControl();return false;}
 }
 const auto uid=e.uid();
 if(data)n.preparedServiceRevision=0;
 const bool sent=managementTrial(n.frame,n.frameBytes);const auto &receipt=h->awdlListenerContextTrace.management;
 const auto preparedTx=itlSharedManagementTx;
 using Tail=ItlAwdl::SharedNativeDiscovery::Tail;
 const auto tail=data && !sent && receipt.residencyUid==uid && receipt.owner.queue==19 &&
     preparedTx && preparedTx->hal==h && preparedTx->queueId==19 &&
     preparedTx->ringIdle(unsigned(h->com.txq[19].cur)) && queueIdle() && stationCurrent() && h->awdlSharedNativeRoleReady()?n.aggregateTail(e,receipt):Tail::Unknown;
 if(tail==Tail::Acked)++n.tailAcked;
 if(tail==Tail::Retry)++n.tailRetry;
 const bool completed=receipt.residencyUid==uid &&
     ((sent&&receipt.error==0&&receipt.residencyCompletion&&!receipt.residencyRevoked) ||
      (tail==Tail::Acked || (!sent&&n.lateTxSuccess(e,receipt))));
 n.lastSubmitted=receipt.owner.attempted&&receipt.submittedNs>0;
 // A scan can begin after the TX visit starts but before descriptor publication.
 // Only an unpublished attempt with idle DMA may yield to the normal station wait.
 const bool stationRefusal=(receipt.error==receipt.ScanDeferred || receipt.error==receipt.StationChanged ||
                        receipt.error==receipt.RoleChanged) && stationBusy();
 // Re-select the lane only while the prepared descriptor is still entirely host-owned.
 const bool reselectData=data && receipt.dataLaneChangedBeforeSubmit() && preparedTx && preparedTx->hal==h &&
    preparedTx->ringIdle(unsigned(h->com.txq[preparedTx->queueId].cur));
 const bool missedControlWindow=!data && (receipt.error==128 || receipt.error==129);
 const bool staleControlService=!data && receipt.error==132 && n.preparedServiceRevision &&
    n.preparedServiceRevision!=ItlAwdl::currentOobRevision() && h->awdlSharedNativeRoleReady();
 if(!sent && !receipt.owner.attempted && !receipt.owner.pending && !receipt.submittedNs &&
    (reselectData || stationRefusal || missedControlWindow || staleControlService ||
     (receipt.error==receipt.ChannelDenied && permissionInvalidated())) && queueIdle()){
  n.recorded(n.frame,n.frameBytes,kind,receipt);
  releaseControl();
  if(!itlSharedManagementTx && (data || n.schedule.cancelUnsubmitted(ItlAwdl::BoundedControlSchedule::Kind(kind)))){
   n.windowMiss=true;n.dataPrepared=false;if(!data)++n.controlDeferrals;return false;
  }
  return false;
 }
 if(data&&!n.lastSubmitted&&(receipt.error==129||receipt.error==133)){
  if(e.count && e.uid()==uid)e.events[e.count-1].uploadSubmitError=uint8_t(receipt.error);
  n.windowMiss=true;n.dataPrepared=false;releaseControl();return false;
 }
 using Ack=ItlP2p::SharedManagementTx::AckResult;
 const auto ack=data && receipt.residencyUid==uid?receipt.ackResult(generation(),n.ticket.dmaEpoch,n.ticket.serial):Ack::None;
 accountNativeReceipt(kind,receipt,completed,ack);
 if(data){
  const unsigned submitted=1+d.pairedTxPending;
  const auto retries=n.tailRetry,done=d.completed;
  finishNativeFollower();
  if(receipt.owner.queue==19 && receipt.residencyUid==uid && n.lastSubmitted){
   auto &lane=h->awdlListenerContextTrace.peerLane;
   const unsigned missed=n.tailRetry-retries+(tail==Tail::Retry);
   const unsigned retired=preparedTx && preparedTx->pair?preparedTx->pair->retiredPrefix:0;
   lane.txBa.finishSupply(submitted,missed,completed && d.completed-done==submitted-1,retired);
   if(missed){
    if(n.claimedTx.length>=74 && n.claimedTx.bytes[20]==6)
     lane.txBa.rememberGap(itlAwdlRocNowNs(),n.quicPorts(n.claimedTx.bytes,false));
    ++lane.txBaTailBatches;lane.tailMs=uint32_t(itlAwdlRocNowNs()/1000000);
    lane.tailFirstSequence=receipt.qosSequence;lane.tailSubmitted=submitted;lane.tailMissing=missed;
   }
  }
 }
 const bool rejectedPeer=data && receipt.owner.queue==IWM_AWDL_PEER_QUEUE &&
     receipt.reclaimedResponseCurrent(generation(),n.ticket.dmaEpoch,n.ticket.serial) &&
     ((receipt.status&IWM_TX_STATUS_MSK)==IWM_TX_STATUS_FAIL_STA_INVALID ||
      (receipt.status&IWM_TX_STATUS_MSK)==IWM_TX_STATUS_FAIL_TID_DISABLE);
 if(rejectedPeer)h->awdlListenerContextTrace.peerLane.disabledSerial=n.ticket.serial;
 if((tail==Tail::Retry || rejectedPeer || ack==Ack::Missing || ack==Ack::UnsupportedTid) && n.lastSubmitted){
  releaseControl();n.dataPrepared=false;
  if(!itlSharedManagementTx && queueIdle()){n.claimedTx.windowRetry=tail==Tail::Retry;n.retryAckMiss=true;return false;}
 }
 if(!data&&n.lastSubmitted)n.controlSequence=uint16_t((n.controlSequence+1)&4095);
 if(!completed && n.lastSubmitted && receipt.residencyUid==uid && n.reclaimedTxEnd(e,receipt,data)){
  releaseControl();
  if(!itlSharedManagementTx && queueIdle() && stationCurrent() && h->awdlSharedNativeRoleReady()){
   if(data){++n.drainedData;n.dataPrepared=false;n.retryAfterEnd=true;}
   else n.retryAfterEnd=n.schedule.retireFlushed(ItlAwdl::BoundedControlSchedule::Kind(kind));
   if(!n.retryAfterEnd){++n.controlFailed;n.schedule.stop();}
   h->awdlSharedNativePublish();h->awdlNativeDiscoveryPublish();return false;
  }
 }
 if(data){
  if(completed){++n.dataCompleted;++d.completed;}else{n.noteTxFailure(receipt);++n.dataFailed;++d.failed;}}
 else{
  n.schedule.complete(completed);
  if(completed){++n.controlCompleted;
   if(n.systemManaged)n.controlAired(proof);
   if(kind==3&&n.preparedServiceRevision){
    ++service.sent;
    if(n.systemManaged && service.currentCompanionPort() && !n.transferRecent(now) &&
       n.modelCurrent(generation(),now) && (!n.receiveServiceAtNs || (now>=n.receiveServiceAtNs && now-n.receiveServiceAtNs>=1000000000ULL)) &&
       n.schedule.nextMif>now && n.schedule.nextMif<n.endNs){
     bool unicast=false;
     for(unsigned i=0;i<d.txCount && !unicast;++i)unicast=!(d.tx[(d.txHead+i)%d.QueueCapacity].bytes[0]&1);
     if(!unicast){
      const auto dueUs=uint32_t((n.schedule.nextMif-now)/1000);
      const auto leadUs=e.lastTxStartDelayUs();
      const auto requestUs=n.idleMifRequestUs(gp2,dueUs,leadUs);
      const auto request=now+uint64_t(requestUs)*1000;
      const auto psf=n.schedule.nextPsf;
      if(requestUs<dueUs && (request>=psf?request-psf:psf-request)>=8000000ULL){
       n.schedule.nextMif=request;++n.idleMifAdvances;
       if(n.advertisedDelay(gp2+requestUs+leadUs))++n.idlePeerMifAdvances;
      }
     }
    }
   }}
  else ++n.controlFailed;
 }
 releaseControl();n.dataPrepared=false;
 // A draining BSD queue may keep reusing TX visits without reaching the RX branch.
 if(data&&completed&&n.lastSubmitted&&e.uid()==uid&&stationCurrent()&&h->awdlSharedNativeRoleReady())
  publishNativeAwWindow(gp2);
 if(!completed){h->awdlSharedNativePublish();h->awdlNativeDiscoveryPublish();}
 return completed;
}
__attribute__((noinline)) ItlP2p::SharedReply ItlListenerContextTransport::nativeRetune(unsigned channel){
 using ItlP2p::SharedReply;
 using Stage=ItlAwdl::SharedNativeDiscovery::RetuneStage;
 auto &n=h->awdlSharedNative;
 const auto from=targetChannel;
 n.retuneStage=Stage::PermissionDenied;
 if(channel==from ||
    !ItlSharedManagementTx::transmitAllowed(h,channel,false,channel!=6))return SharedReply::NotSubmitted;
 bool measure=false;
 const auto peerSupportsWide=[&]{
  const auto *peer=ItlAwdl::peerTableFind(n.peers,n.transferPeer);
  if(n.wideRefused || (channel==149 && h->awdlWidePhyFailedGeneration==n.ticket.generation) ||
     !peer || peer->channels.encoding!=3 || !ItlSharedManagementTx::wideAllowed(h,channel))return false;
  for(unsigned i=0;i<peer->channels.count;++i){
   const auto &slot=peer->channels.entries[i];
   if(slot.channel==channel && slot.auxiliary==128)return true;
  }
  return false;
 };
 auto usefulPeerMove=[&](uint64_t now){
  if(from!=149 || !n.preferWideDiscovery || !n.wide80 || channel==6)return true;
  uint16_t granted=0;
  if(now<n.epochHostNs || !ItlSharedNativeVisitMask(n.owner,channel,granted)){
   ++n.retuneChecks.maskUnavailable;return false;
  }
  const auto &peer=h->awdlListenerContextTrace.peerLane;
  const bool bound=peer.matches(n.ticket.serial,n.transferPeer);
  // A retained empty receive agreement can outlive file activity. Protect
  // pending setup and buffered MPDUs here; the model also guards fresh bulk RX.
  return n.admitPeerMove(channel,granted,n.epochGp2+uint32_t((now-n.epochHostNs)/1000),now,measure,
      bound && peer.txBa.phase==ItlAwdl::PeerTxBa::Ready,bound && peer.rxMoveBusy(),
      h->awdlNativeDiscovery.incomingOpen(n.transferPeer,now)!=0,peerSupportsWide());
 };
 n.retuneStage=Stage::PeerScheduleChanged;
 const auto retuneAt=itlAwdlRocNowNs();
 if(!usefulPeerMove(retuneAt))return SharedReply::NotSubmitted;
 n.retuneStage=Stage::RetiringVisit;
 if(!retireResidency())return SharedReply::Unknown;
 n.retuneStage=Stage::StationBusy;
 if(!stationCurrent() || !h->awdlSharedNativeRoleReady(true) || !h->awdlSharedScanQuiet() ||
    h->awdlScanPlan.yield || h->com.sc_ic.ic_mgt_timer)return SharedReply::NotSubmitted;
 const auto &d=h->awdlNativeDiscovery;
 const auto now=itlAwdlRocNowNs();
 if(now<n.epochHostNs)return SharedReply::NotSubmitted;

 const bool discoveryMove=n.preferWideDiscovery && channel==149 &&
     h->awdlWidePhyFailedGeneration!=n.ticket.generation && ItlSharedManagementTx::wideAllowed(h,channel);
 n.retuneStage=Stage::PeerScheduleChanged;
 auto stillWanted=[&](uint64_t at){
  if(at<n.epochHostNs || nativeTransferChoice(h,n,d,n.epochGp2+uint32_t((at-n.epochHostNs)/1000),at)!=channel){
   ++n.retuneChecks.choiceChanged;return false;
  }
  if(channel!=6 && !discoveryMove && !n.transferPeerQueued(d,at)){++n.retuneChecks.queueEmpty;return false;}
  return true;
 };
 if(!stillWanted(now) || !usefulPeerMove(now))return SharedReply::NotSubmitted;
 n.retuneStage=Stage::PermissionDenied;
 if(!ItlSharedManagementTx::transmitAllowed(h,channel,false,channel!=6))return SharedReply::NotSubmitted;
 n.retuneStage=Stage::SuspendingStation;
 const auto *image=h->awdlListenerContextTrace.currentMacImage(n.ticket);
 if(!image || !ItlP2p::listenerTxProfileMatches(*image,from<=14))return SharedReply::Unknown;
 iwm_mac_ctx_cmd previous=*image, next=*image;
 // quiesceStation removes peer BA and restores the discovery filter before either image is used.
 if(h->awdlListenerContextTrace.peerLane.filter.saved)
  previous.filter_flags=next.filter_flags=h->awdlListenerContextTrace.peerLane.filter.discovery.filter_flags;
 previous.action=next.action=htole32(2);
 next.cck_rates=htole32(channel<=14?15:0);
 ItlP2p::listenerTxProfile(next,channel<=14);
 // Once retuning begins, normal ordered delivery rejects the old channel.
 // Let the BSD pump finish buffered MPDUs before a discretionary channel move.
 const auto &lane=h->awdlListenerContextTrace.peerLane;
 if(lane.matches(n.ticket.serial,lane.address) && n.modelCurrent(n.ticket.generation,itlAwdlRocNowNs()) &&
    n.peerReady(d,lane.address) && d.open && activeTransmitAllowed()){
  for(auto window:lane.rxBa)if(window && window->installed && window->modelEpoch==n.modelEpoch && window->present){
   n.retuneStage=Stage::StationBusy;return SharedReply::NotSubmitted;
  }
 }
 n.retuning=true;
 struct Retuning {bool &active;~Retuning(){active=false;}} retuning{n.retuning};
 // Keep the lease over queue2 while the firmware station is absent.
 if(!quiesceStation() || !h->awdlListenerStation.suspended(n.ticket))return SharedReply::Unknown;
 const auto beforeMove=itlAwdlRocNowNs();
 const bool confirmed=stillWanted(beforeMove) && usefulPeerMove(beforeMove);
 auto moved=SharedReply::NotSubmitted;
 if(!confirmed)n.retuneStage=Stage::PeerScheduleChanged;
 else if(!stationCurrent() || h->com.sc_ic.ic_mgt_timer)n.retuneStage=Stage::StationBusy;
 else if(!ItlSharedManagementTx::transmitAllowed(h,channel,false,channel!=6))n.retuneStage=Stage::PermissionDenied;
 else{
  n.retuneStage=Stage::FirmwareMove;
  const auto reason=n.retuneChecks.returnReason;
  const bool wide=discoveryMove || peerSupportsWide();
  moved=ItlP2p::retuneListener(*this,h->awdlSharedMacResources,n.ticket,from,channel,previous,next,n.wide80,wide);
  if(wide && moved==SharedReply::NotSubmitted)n.wideRefused=true;
  if(moved==SharedReply::Accepted){
   n.wide80=wide;
   if(from!=149 && channel==149)n.retuneChecks.lastReturnReason=reason;
  }
 }
 if(moved==SharedReply::Unknown)return SharedReply::Unknown;
 if(configureStation()!=SharedReply::Accepted){n.retuneStage=Stage::RestoringStation;return SharedReply::Unknown;}
 n.retuning=false;
 if(moved==SharedReply::Accepted){
  n.retuneStage=Stage::Moved;
  if(measure)++n.retuneChecks.measuredMoves;
  const auto movedAt=itlAwdlRocNowNs();
  n.radioRetunedNs=movedAt;n.alternateUploadAckNs=0;
  n.scheduleDiscoveryReturn(d,channel,n.epochGp2+uint32_t((movedAt-n.epochHostNs)/1000),movedAt);
  if(n.systemManaged)n.advertisedSlots=0;
  n.alternateLastScheduleNs=n.alternateLastRxNs=0;
  n.radioChannel=uint8_t(channel);targetChannel=channel;native149=channel!=6;initialWide=n.wide80;
  for(auto &flow:n.transferFlows){
   if(&flow==&n.transferFlows[n.transferFlowIndex] && n.preferWideDiscovery && flow.comparable()){
    // Include both station rebuilds when a coexistence visit must return to discovery.
    flow.moved(from,channel,movedAt,retuneAt,n.discoveryReturnNs!=0);
   }else flow.comparison.reset();
  }
  n.transferChannelTrial.moved(uint8_t(channel),movedAt);
  n.awWindow={};n.dataPrepared=false;n.requestWindow={};n.startedWindow={};
  h->awdlSharedNativePublish();
 }
 return moved;
}
void ItlListenerContextTransport::tryNativeFollower(ItlSharedManagementTx &first,const uint8_t *source){
 auto &n=h->awdlSharedNative;auto &d=h->awdlNativeDiscovery;
 const auto now=itlAwdlRocNowNs();
 if(!n.systemManaged || !n.dataPrepared || !d.sharedBsd || !d.txCount || !n.transferRecent(now))return;
 const auto &head=n.claimedTx;
 const auto eligible=[&](const ItlAwdl::NativeDiscoverySession::Packet &packet){
  return first.queueId==IWM_AWDL_AGG_QUEUE?n.aggregateTxPacket(packet,now):n.bulkTxPacket(packet,now);
 };
 if(!eligible(head) || memcmp(head.bytes,n.transferPeer,6))return;
 auto *pair=first.pair;
 const unsigned previousCount=pair?pair->count:0;
 const unsigned retired=pair?pair->retiredPrefix:0;
 auto &lane=h->awdlListenerContextTrace.peerLane;
 const unsigned limit=first.queueId==IWM_AWDL_AGG_QUEUE?lane.txBa.postingLimit(retired):2;
 while(d.txCount && (!pair || pair->count<limit)){
  unsigned offset=0;
  const auto &front=d.tx[d.txHead];
  // A different tuple on the same peer can also be waiting for a closed window.
  if(!d.queuedPacketCurrent(front,now) || memcmp(front.bytes,head.bytes,6) ||
     front.length<62 || front.bytes[20]!=head.bytes[20] || memcmp(front.bytes+54,head.bytes+54,4)){
   if(!n.epochHostNs || now<n.epochHostNs)break;
   const auto gp2=n.epochGp2+uint32_t((now-n.epochHostNs)/1000);
   ItlAwdl::SharedNativeDiscovery::WindowSample window;
   if(n.selectWindow(window,d,gp2,now,first.evidence.residencyUid,0,offset,false,true)!=0)break;
   // Let the normal sender service another ready destination, handshake or retry.
   const auto &selected=d.tx[(d.txHead+offset)%d.QueueCapacity];
   if(memcmp(selected.bytes,head.bytes,6) || selected.basicRetry() || n.discoveryHandshake(selected,now) || n.serviceReply(d,selected,now))break;
   offset=n.nextFlowPacket(d,offset,now);
  }
  const auto &next=d.tx[(d.txHead+offset)%d.QueueCapacity];
  if(!d.queuedPacketCurrent(next,now) || !eligible(next) || head.bytes[20]!=next.bytes[20] || memcmp(head.bytes,next.bytes,12) ||
     memcmp(head.bytes+22,next.bytes+22,36))break;
  if(!pair){pair=new ItlNativeTxPair(h);if(!pair)break;pair->firstPacket=head;}
  const auto i=pair->count;
  if(i==ItlAwdl::PeerTxBa::FirstDoorbell && !pair->notifiedCount){
   // Start the first group while the host prepares the refill for this same grant.
   first.doorbell();pair->notifiedCount=i;++lane.txBaRefillVisits;
  }
  if(i>=4 && !(i%4) && !pair->prepareRefill(h,i))break;
  auto &previous=pair->member(first,i-1);
  // Keep the queued packet in place until its descriptor is published.
  n.claimedTx=next;n.frameBytes=0;
  auto &second=pair->member(first,i);
  second.olderCount=i-1;
  pair->buffers[i-1]=previous.held;
  second.older=pair->buffers;
  second.native149=first.native149;
  const bool sent=ItlAwdl::encodeData(next.bytes,next.length,n.local,(d.wifiSequence+1)&4095,(d.awdlSequence+1)&4095,
      n.frame,sizeof(n.frame),n.frameBytes)==ItlAwdl::DataError::Ok &&
      second.startFrame(first.ticket,source,first.targetChannel,n.frame,n.frameBytes,&previous,retired);
  n.claimedTx=pair->firstPacket;n.frameBytes=first.buffer.length;memcpy(n.frame,first.buffer.storage,n.frameBytes);
  if(!sent){
   pair->refillClosed=true;
   if(i>=ItlAwdl::PeerTxBa::FirstDoorbell && (second.evidence.error==129 || second.evidence.error==133))
    ++lane.txBaRefillWindowRefusals;
   break;
  }
  first.pair=pair;++pair->count;d.pairedTxPending=i;
  if(i>=ItlAwdl::PeerTxBa::FirstDoorbell){
   // Expose this checked descriptor before preparing another can wait on the NIC.
   first.doorbell();pair->notifiedCount=pair->count;++lane.txBaRefillFrames;
  }
  d.removeWindowTx(offset,pair->packet(i),pair->ids[i-1]);
  d.state(pair->ids[i-1],d.Submitted);
  d.wifiSequence=(d.wifiSequence+1)&4095;d.awdlSequence=(d.awdlSequence+1)&4095;
 }
 if(pair && !first.pair){delete pair;return;}
 if(!pair || first.queueId!=IWM_AWDL_AGG_QUEUE || pair->count==previousCount)return;
 // The gate still excludes callbacks. Publish retire bounds before sleeping.
 for(unsigned j=0;j<pair->count;++j)pair->member(first,j).evidence.maxRetireAdvance=pair->count-j;
 if(previousCount)lane.txBaLiveRefills+=pair->count-previousCount;
 if(pair->count>16 && previousCount<=16)++lane.txBaBeyond16;
 if(pair->count>32 && previousCount<=32)++lane.txBaBeyond32;
}
void ItlListenerContextTransport::finishNativeFollower(){
 auto first=itlSharedManagementTx;if(!first || !first->pair)return;
 auto &pair=*first->pair;
 auto &n=h->awdlSharedNative;auto &d=h->awdlNativeDiscovery;auto &lease=h->awdlListenerContextTrace.residency;
 // TCP feedback advances a sequence high-water mark. Account in submission
 // order, then prepend only the retry subset in reverse under the same gate.
 uint64_t retryMask=0,windowMask=0;
 for(unsigned i=1;i<pair.count;++i){
  auto &second=pair.member(*first,i);auto &r=second.evidence;
  --d.pairedTxPending;
  if(r.owner.pending){r.owner.quarantine();r.error=124;}
  if(r.reclaimed && !r.residencyCompletion)r.error=131;
  r.flushSubmittedNs=first->evidence.flushSubmittedNs;
  const auto ack=r.ackResult(generation(),n.ticket.dmaEpoch,n.ticket.serial);
  using Tail=ItlAwdl::SharedNativeDiscovery::Tail;
  const auto tail=r.error==131 && r.owner.queue==19 && !first->evidence.owner.pending &&
      first->ringIdle(unsigned(h->com.txq[19].cur)) && queueIdle() &&
      stationCurrent() && h->awdlSharedNativeRoleReady()?n.aggregateTail(lease,r):Tail::Unknown;
  if(tail==Tail::Acked)++n.tailAcked;
  if(tail==Tail::Retry)++n.tailRetry;
  const bool complete=r.reclaimedResponseCurrent(generation(),n.ticket.dmaEpoch,n.ticket.serial) &&
     ((r.residencyCompletion && !r.residencyRevoked && ((r.status&255)==1 || (r.status&255)==2)) || tail==Tail::Acked || n.lateTxSuccess(lease,r));
  n.claimedTx=pair.packet(i);n.frameBytes=second.buffer.length;memcpy(n.frame,second.buffer.storage,n.frameBytes);
  accountNativeReceipt(8,r,complete,ack);
  using Ack=ItlP2p::SharedManagementTx::AckResult;
  if(r.shortRefill){
   ++n.shortRefills;
   if(complete && ack==Ack::Acked)++n.shortRefillAcked;
  }
  const bool drained=n.reclaimedTxEnd(lease,r) && stationCurrent() && h->awdlSharedNativeRoleReady();
  if(!r.owner.pending && !first->evidence.owner.pending && queueIdle() && (ack==Ack::Missing || ack==Ack::UnsupportedTid || drained || tail==Tail::Retry)){
   if(drained)++n.drainedData;
   retryMask|=uint64_t(1)<<i;
   if(tail==Tail::Retry)windowMask|=uint64_t(1)<<i;
  }else{
   d.state(pair.ids[i-1],complete?d.Drained:d.TransportFailed);
   if(complete){++n.dataCompleted;++d.completed;}else{n.noteTxFailure(r);++n.dataFailed;++d.failed;n.stopReason=6;}
  }
 }
 for(unsigned i=pair.count;i>1;){
  --i;
  if(!(retryMask&(uint64_t(1)<<i)))continue;
   const auto &p=pair.packet(i);
   if(!d.retryFront(p.bytes,p.length,p.softwareRetries,pair.ids[i-1],itlAwdlRocNowNs(),p.at,p.sparseQuic,p.model,(windowMask&(uint64_t(1)<<i))!=0)){
    d.state(pair.ids[i-1],d.RetryExhausted);++d.failed;
   }
 }
 if(d.waitingPorts && d.txCount<d.peerLimit(d.waitingPeer))h->getMainCommandGate()->commandWakeup(&d.waitingPorts,false);
 n.claimedTx=pair.firstPacket;n.frameBytes=first->buffer.length;memcpy(n.frame,first->buffer.storage,n.frameBytes);
}
bool ItlListenerContextTransport::nativeTrial(){
 auto &n=h->awdlSharedNative;auto &d=h->awdlNativeDiscovery;auto &o=h->awdlNativeSearch;auto &e=h->awdlListenerContextTrace.residency;
 auto root=h->getController();const auto now=itlAwdlRocNowNs();uint8_t local[6];
 // A new explicit scope may replace failed metadata only after the old shared
 // hardware and native callback pins really retired and current STA recovered.
 if(n.retired&&o.matches(n.epoch)&&o.phase==ItlAwdl::NativeSearchOwner::Phase::Failed&&stationCurrent()&&
    !ItlSharedNativeControlBusy(h->getController())&&(!d.used||d.canRearmShared(o.epoch))){
  ItlAwdl::NativeSearchOwner next;next.epoch=o.epoch;o=next;
 }
 if(!root||!endpoint.current()||!address(local)||o.active()||n.active||h->awdlIbssWorkPending||
    (d.used&&!d.canRearmShared(o.epoch))||ItlSharedNativeControlBusy(h->getController())||
    now>=h->awdlListenerContextTrace.control.endNs||
    h->awdlIbssWorkerEpoch>=UINT32_MAX)return false;
 if(!retireResidency())return false;
 const auto epoch=h->awdlIbssWorkerEpoch+1;
 const auto bootstrapEnd=h->awdlListenerContextTrace.control.endNs;
 const auto handoffNow=itlAwdlRocNowNs();
 if(handoffNow>=bootstrapEnd)return false;
 if(!o.commit(epoch,local,handoffNow,ItlAwdl::nativeReceiveLimit(extendedNative),extendedNative)||!o.bindGeneration(epoch,generation())||!o.configured(epoch,generation(),handoffNow))return false;
 auto end=o.deadlineNs;
 h->awdlIbssWorkerEpoch=epoch;
 if(!n.begin(h->awdlListenerContextTrace.state.ticket,reinterpret_cast<uintptr_t>(endpoint.owner),epoch,local,handoffNow,end,extendedNative)){
  o.stop(epoch,1);o.restoring(epoch,generation());o.finish(epoch,true,true,false);return false;
 }
 o.systemManaged=n.systemManaged=systemManaged;
 if(systemManaged)n.advertisedSlots=0;
 e.nativeData=true; // Native history may recycle only after END and actual transport retirement.
 if(d.used)d.resetAfterRetirement();
 n.radioChannel=uint8_t(targetChannel);n.wide80=initialWide;n.preferWideDiscovery=preferWideDiscovery;
 if(h->awdlNativeElectionMetricValid)n.selfMetric=h->awdlNativeElectionMetricRequested;
 n.importBootstrap(h->awdlListenerContextTrace.control,handoffNow);
 n.submitStatus=uint32_t(ItlSharedNativeControlSubmit(h->getController(),epoch));
 const bool submitted=n.submitStatus==uint32_t(kIOReturnSuccess);
  const uint64_t receiveSpan=uint64_t(ItlP2p::ListenerTimeEvent::ReceiveLookaheadUs)*1000;


 uint64_t lastSnapshotNs=0;
 uint64_t upgradeRetryNs=0,fallbackRetryNs=0;
 const bool autoRetune=systemManaged && (!native149 || preferWideDiscovery) && !unassociated;
 bool stationProbeYielding=false, retried149Control=false, retriedFirstControl=false;
 while(submitted&&nativeStationCurrent(end)&&h->awdlSharedNativeCurrent()&&itlAwdlRocNowNs()+2000000ULL<end){
  if(__atomic_exchange_n(&h->awdlHostSearchStopPending,0,__ATOMIC_SEQ_CST)){
   const auto requested=__atomic_load_n(&h->awdlHostSearchStopEpoch,__ATOMIC_SEQ_CST);
   if(requested==epoch){n.stopReason=9;n.stopping=true;o.stop(epoch,1);break;}
  }
  // A completed native job can no longer initialize or retain this BSD session.
  if(!ItlSharedNativeControlBusy(h->getController())){n.stopReason=11;break;}
  if(gItlNativeUmi.waiting(h,epoch) && !gItlNativeUmi.flight && itlAwdlRocNowNs()>=gItlNativeUmi.deadlineNs)
   itlSharedUmiFinish(h->getController(),h,epoch,gItlNativeUmi.queued,false,false,0);
  // Yield only between confirmed visits; the scan never borrows a live TX lease.
  if(h->awdlScanPlan.yield){
   if(n.homeBeacon.intervalTu)n.homeBeacon.sinceNs=0;
   if(!retireResidency()){n.residencyExit=decltype(n.residencyExit)::ScanYield;n.stopReason=7;break;}
   h->getMainCommandGate()->commandWakeup(&h->awdlScanPlan,false);
   uint64_t deadline;clock_interval_to_deadline(1,kMillisecondScale,&deadline);
   const auto sleep=h->getMainCommandGate()->commandSleep(&h->awdlListenerContextTrace.control,deadline,THREAD_UNINT);
   if(sleep!=THREAD_TIMED_OUT&&sleep!=THREAD_AWAKENED){n.stopReason=8;break;}
   continue;
  }
  const auto clockNow=itlAwdlRocNowNs();
  if(n.systemClockRenewalDue(clockNow) && h->iwm_nic_lock(&h->com)){
   const auto gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);
   h->iwm_nic_unlock(&h->com);
   const auto after=itlAwdlRocNowNs();
   if(after>=clockNow && after-clockNow<=2000000 && n.renewSystemClock(gp2,clockNow+(after-clockNow)/2)){
    o.startNs=n.epochHostNs;
    end=o.deadlineNs=n.endNs;
    if(d.used && d.epoch==epoch && !d.closed)d.endNs=end;
   }
  }
  if(!unassociated && n.homeBeacon.checkAtNs)
   n.homeBeacon.followup(clockNow,h->com.sc_ic.ic_mgt_timer!=0);
  // A directed probe reply clears the station timer before the next periodic beacon.
  if(!unassociated && (n.homeBeacon.intervalTu || h->com.sc_ic.ic_mgt_timer)){
   if(!stationProbeYielding){
    uint64_t evidence[]={clockNow,generation(),epoch,uint32_t(h->com.sc_ic.ic_mgt_timer),e.count?e.uid():0};
    root->setProperty("ItlStationBeaconAwdlYield",evidence,sizeof(evidence));
    stationProbeYielding=true;
   }
   if(!retireResidency()){n.residencyExit=decltype(n.residencyExit)::BeaconYield;n.stopReason=7;break;}
   // END can sleep. Revalidate before issuing a single directed retry
   // on the home PHY. net80211 normally arms a fresh five-tick timer on
   // success. Preserve the original deadline and any synchronous reply.
   auto &ic=h->com.sc_ic;
   const int remaining=ic.ic_mgt_timer;
   if(n.systemManaged && n.homeBeacon.requests && stationCurrent() &&
      h->awdlSharedNativeCurrent(true) && !n.stopping && !h->awdlScanPlan.yield &&
      ic.ic_state==IEEE80211_S_RUN && ic.ic_bss && ic.ic_send_mgmt &&
      n.homeBeacon.retryProbe(remaining,IEEE80211_TRANS_WAIT)){
    const auto gen=generation();
    auto *ap=ic.ic_bss;
    const int err=IEEE80211_SEND_MGMT(&ic,ap,IEEE80211_FC0_SUBTYPE_PROBE_REQ,0);
    if(generation()!=gen || ic.ic_bss!=ap || ic.ic_state!=IEEE80211_S_RUN)continue;
    if(err)++n.homeBeacon.probeErrors;
    else if(ic.ic_mgt_timer==IEEE80211_TRANS_WAIT)ic.ic_mgt_timer=remaining;
   }
   if(!n.homeBeacon.waitAfterRetirement(itlAwdlRocNowNs()) && !ic.ic_mgt_timer)continue;
   uint64_t deadline;clock_interval_to_deadline(2,kMillisecondScale,&deadline);
   const auto sleep=h->getMainCommandGate()->commandSleep(&h->awdlListenerContextTrace.control,deadline,THREAD_UNINT);
   if(sleep!=THREAD_TIMED_OUT&&sleep!=THREAD_AWAKENED){n.stopReason=8;break;}
   continue;
  }
  n.homeBeacon.retriedProbe=false;
  stationProbeYielding=false;
  // A CHUB notification invalidates the regulatory profile even if the scan
  // has already returned the radio. Quiesce the visit before GET_CURRENT.
  if(permissionInvalidated()){
   if(!retireResidency()){n.stopReason=10;break;}
   if(stationReasons()==64 && h->awdlSharedNativeCurrent(true))continue;
   const auto &query=h->awdlListenerContextTrace.permission;
   const auto priorQuery=query.startedNs;
   if(!refreshPermission(true)){
    if(query.startedNs!=priorQuery && !query.error && query.chubAfter!=query.chubBefore &&
       h->awdlSharedNativeCurrent(true))continue;
    n.stopReason=10;break;
   }
   if(!activeTransmitAllowed()){
    if(!autoRetune || !n.preferWideDiscovery || n.radioChannel==6 ||
       nativeRetune(6)!=ItlP2p::SharedReply::Accepted){n.stopReason=10;break;}
   }
   continue;
  }
  // A configured native manager may re-enter through SYNC_PARAMS alone.
  // Consume its validated request after the station scan has released the radio.
  if(!n.roleAccepted && n.paramsPrepared){
   if(h->awdlSharedNativeStartMaster(endpoint.owner,n.requestedPeriod,true)!=kIOReturnSuccess){
    if(stationReasons()==64 && h->awdlSharedNativeCurrent(true))continue;
    n.stopReason=12;break;
   }
  }
  // Role admission samples the clock; schedule ticks must follow that sample.
  const auto tick=itlAwdlRocNowNs();
  if(n.bsdOpened && n.confirmed()){
   const auto setups=h->awdlListenerContextTrace.peerLane.setups, removals=h->awdlListenerContextTrace.peerLane.removals;
   configurePeerLane(tick);
   if(setups!=h->awdlListenerContextTrace.peerLane.setups || removals!=h->awdlListenerContextTrace.peerLane.removals)continue;
   if(servicePeerBa(tick))continue;
  }
  if(autoRetune && n.bsdOpened && n.confirmed() && tick>=n.epochHostNs){
   const auto gp2=n.epochGp2+uint32_t((tick-n.epochHostNs)/1000);
   const auto selected=nativeTransferChoice(h,n,d,gp2,tick);
   const unsigned channel=selected;
   auto &retryAt=n.returningToDiscovery(channel)?fallbackRetryNs:upgradeRetryNs;
   if(channel!=n.radioChannel && tick>=retryAt && (channel==6 || (n.preferWideDiscovery && channel==149) || n.transferPeerQueued(d,tick))){
    using Discovery=ItlAwdl::SharedNativeDiscovery;
    using Stage=Discovery::RetuneStage;
    const auto previousChannel=n.radioChannel;
    const bool previousWide=n.wide80;
    const bool previouslyRefused=n.wideRefused;
    const auto moved=nativeRetune(channel);
    if(moved==ItlP2p::SharedReply::Unknown){n.stopReason=13;break;}
    const bool deferred=(!previouslyRefused && n.wideRefused) || n.retuneStage==Stage::StationBusy || n.retuneStage==Stage::PeerScheduleChanged;
    // A local deferral did not issue a firmware move. Retry after one peer channel cycle.
    constexpr uint64_t peerCycleNs=uint64_t(ItlAwdl::NativeSyncProfile::periodUs)*ItlAwdl::kChannelSequenceSlots*1000;
    const auto finished=itlAwdlRocNowNs();
    retryAt=finished+(deferred?peerCycleNs:Discovery::RetargetIntervalNs);
    if(moved==ItlP2p::SharedReply::Accepted){
     // Forbidden throttles a PHY upgrade after a regulatory move. A peer
     // schedule fallback on a still-permitted PHY needs only a fresh baseline.
     const bool peerFallback=(channel==6 || (channel==149 && n.preferWideDiscovery)) &&
         ItlSharedManagementTx::transmitAllowed(h,previousChannel,false,true) &&
         (!previousWide || ItlSharedManagementTx::wideAllowed(h,previousChannel));
     upgradeRetryNs=finished+(peerFallback?peerCycleNs:Discovery::RetargetIntervalNs);
     fallbackRetryNs=0;
     continue;
    }
   }
  }
  // Match the IWX reference's one-second routine diagnostics cadence. The
  // in-memory receipts, counters and DMA wakeups remain per frame.
  if(!lastSnapshotNs || tick-lastSnapshotNs>=1000000000ULL){
   h->awdlListenerContextPublish();h->awdlSharedNativePublish();h->awdlNativeDiscoveryPublish();lastSnapshotNs=tick;
  }
  bool waitForDataVisit=false, plannedData=false;
  bool retry149Control=false;
  if(n.roleAccepted){
   const auto kind=n.schedule.due(generation(),tick,end>tick&&end-tick>=ItlAwdl::kSelfControlHorizonNs);
   // nativeSend(control) retires the current visit. Drain eligible BSD traffic
   // in the already-running TX event first, until its original deadline.
   const bool reuseTxVisit=d.open && d.txCount && e.eventCompletionInWindow(e.uid(),tick,2);
   if(kind!=ItlAwdl::BoundedControlSchedule::None && !reuseTxVisit && !n.awaitReceiveFeedback(d,e,tick)){
    const auto alignedBefore=n.alignedUploadControls;
    if(!nativeSend(kind)){
     if(n.alignedUploadControls!=alignedBefore)continue;
     if(!n.retryAfterEnd && (!n.windowMiss||n.lastSubmitted)){
      // Retry only a cold pre-publication failure with a fully retired visit.
      if(n.systemManaged && !n.bsdOpened && !retriedFirstControl && !n.lastSubmitted &&
         !n.schedule.submitted && !n.schedule.pending && !n.schedule.stopped &&
         !itlSharedManagementTx && queueIdle() && e.same(n.ticket) &&
         h->awdlSharedNativeRoleReady() && stationCurrent() && retireResidency() &&
         !e.blocked() && !itlSharedManagementTx && queueIdle()){
       retriedFirstControl=true;
       continue;
      }
      n.stopStationReasons=stationReasons(&n.stopStationMacPending);
      n.stopStationFlags=h->com.sc_flags;n.stopReason=4;break;
     }
     if(n.windowMiss && !h->awdlSharedNativeCurrent())continue;
     // A full receive visit after every refused TX can repeat the same
     // scheduling conflict. Try once without the intervening RX visit.
     retry149Control=native149 && !retried149Control && n.windowMiss &&
         !n.lastSubmitted && e.retiredStartRefusal();
    }
   }
   // One due control frame per turn; overdue control must not starve copied BSD packets.
   if(e.eventSubmissionCurrent(e.uid(),2) && servicePeerBa(itlAwdlRocNowNs()))continue;
   const auto dataTick=itlAwdlRocNowNs();
   if(d.open&&h->awdlNativeDiscoveryReady()&&n.modelCurrent(generation(),dataTick)){
    h->awdlSharedNativeLearnPeers();
    // Finish blocking RX/TX preparation while the BSD head still belongs to the queue.
    d.discardExpiredTx(dataTick);
    if(d.waitingPorts && d.txCount<d.peerLimit(d.waitingPeer))h->getMainCommandGate()->commandWakeup(&d.waitingPorts,false);
    const bool wantUmi=nativeUmiPeer()!=nullptr;
    using TimeEvent=ItlP2p::ListenerTimeEvent;
    constexpr unsigned shortLead=(TimeEvent::DurationTu*1024-TimeEvent::GuardUs)/2;
    const auto estimated=n.epochGp2+uint32_t((dataTick-n.epochHostNs)/1000);
    const bool wantBaAnswer=n.epochHostNs && dataTick>=n.epochHostNs &&
        peerBaAnswerDelay(estimated,dataTick,TimeEvent::DataReceiveLookaheadUs)!=n.NoVisit;
    bool slotReady=d.txCount!=0 || wantUmi || wantBaAnswer;
    // A confirmed download can receive its next burst and return feedback in the same event.
    if(!slotReady && !e.blocked() && n.epochHostNs && dataTick>=n.epochHostNs){
     slotReady=n.bulkTxVisitFits(d,0,estimated,dataTick,e.lastTxStartDelayUs());
    }
    if(slotReady && !e.eventSubmissionCurrent(e.uid(),2)){
     if(!retireResidency()){n.stopReason=5;break;}
     if(h->awdlScanPlan.yield)continue;
     if(stationReasons()==64 && h->awdlSharedNativeCurrent(true))continue;
     if(!roomResidency()){n.stopReason=5;break;}
     if(!h->iwm_nic_lock(&h->com)){n.stopReason=5;break;}
     const auto clock=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
     const auto planTick=itlAwdlRocNowNs();
     d.discardExpiredTx(planTick);
     bool bulkVisit=false,queuedDataGrant=false;
     if(!h->awdlNativeDiscoveryReady())slotReady=false;
     else if(!d.txCount){
      bulkVisit=n.bulkTxVisitFits(d,0,clock,planTick,e.lastTxStartDelayUs());
      slotReady=bulkVisit;
     }
     else{
      unsigned selected=0;
      const uint32_t lead=e.lastTxStartDelayUs();
      // A missing short-horizon visit falls back to full RX without a home PHY.
      // Look across that whole residency so it cannot cover a queued TX opportunity.
      const auto horizon=n.ticket.homePhy==ItlP2p::Invalid?ItlP2p::ListenerTimeEvent::ReceiveLookaheadUs:
       ItlP2p::ListenerTimeEvent::DataReceiveLookaheadUs;
      const auto delay=n.selectWindow(n.requestWindow,d,clock+lead,planTick+uint64_t(lead)*1000,0,horizon,selected);
      n.requestWindow.leadUs=lead;plannedData=true;
      const auto &candidate=d.tx[(d.txHead+selected)%d.QueueCapacity];
      bulkVisit=delay!=n.NoVisit && n.bulkTxVisitFits(d,selected,clock,planTick,lead,true);
      // A finite grant may start before the peer AW. The actual sender rechecks
      // the peer clock at START and again before publishing the descriptor.
      const bool feedback=n.receiveFeedback(candidate,planTick,true);
      const bool upload=!feedback && n.uploadWindowPacket(candidate,planTick);
      // A data-only grant need not spend its first half waiting for the peer.
      // Shift it only when a full long grant still fits at the opening.
      if(bulkVisit && upload && delay>shortLead &&
         n.bulkTxVisitFits(d,selected,clock+delay,planTick+uint64_t(delay)*1000,lead))bulkVisit=false;
      queuedDataGrant=bulkVisit && (upload || feedback);
      slotReady=delay==0 || bulkVisit || (delay<=shortLead &&
          ((candidate.sparseQuic && n.quicTx(candidate,planTick)) || upload ||
           n.serviceReply(d,candidate,planTick) || feedback));
      // A short grant for queued background work can also carry an active
      // receive burst when its full predicted window is available.
      if(!bulkVisit && n.receiveGrantFits(d,clock,planTick,lead,true)){
       bulkVisit=true;slotReady=true;queuedDataGrant=true;
      }else if(!slotReady && n.receiveGrantFits(d,clock,planTick,lead)){
       bulkVisit=true;slotReady=true;
      }
      waitForDataVisit=!slotReady && delay!=n.NoVisit;
      if(delay!=0)d.waiting(d.Window);
     }
     const bool reserveForReceive=slotReady && !d.txCount;
     const auto *umiPeer=wantUmi?nativeUmiPeer():nullptr;
     if(!slotReady && umiPeer){
      const auto lead=e.lastTxStartDelayUs();
      const auto delay=n.dataVisitDelay(umiPeer,clock+lead,planTick+uint64_t(lead)*1000,
                                        ItlP2p::ListenerTimeEvent::DataReceiveLookaheadUs);
      slotReady=delay==0;
      if(delay!=n.NoVisit && delay)waitForDataVisit=true;
     }
     const auto lead=e.lastTxStartDelayUs();
     const auto answerDelay=wantBaAnswer ?
        peerBaAnswerDelay(clock+lead,planTick+uint64_t(lead)*1000,TimeEvent::DataReceiveLookaheadUs):n.NoVisit;
     const bool answerGrant=answerDelay<=shortLead;
     waitForDataVisit|=answerDelay!=n.NoVisit && !answerGrant && !slotReady;
     slotReady|=answerGrant;
     if(slotReady&&!acquireResidency(clock,bulkVisit)){
      // The BSD packet is still queued if START and END beat the waiter.
      const bool retired=!itlSharedManagementTx && retireResidency() && queueIdle() && e.same(n.ticket);
      const bool late=retired && e.retiredLateTx(planTick);
      if(!retired || (!late && !e.retiredStartRefusal() && !e.retiredScanTx(planTick)) ||
         !nativeStationCurrent(n.endNs)){n.stopReason=5;break;}
      const auto &visit=e.events[e.count-1];
      const bool refusedBulk=bulkVisit && visit.requestedNs>=planTick &&
          ItlP2p::ListenerTimeEvent::read(visit.add+28)==ItlP2p::ListenerTimeEvent::BulkTxTu && e.retiredStartRefusal();
      if(refusedBulk)n.recordBulkRefusal(itlAwdlRocNowNs(),visit,false);
      e.events[e.count-1].recovered=late?5:2;
      ++n.slotWaits;
      // Replan the shorter TX before an idle receive visit can cover this opening.
      if(late || (refusedBulk && queuedDataGrant))continue;
      slotReady=false;
     }else if(slotReady){
      if(reserveForReceive){
       ++n.receiveReservations;
       if(n.replyPending(d,planTick))++n.replyReservations;
      }
      if(bulkVisit)noteNativeReceiveGrant(planTick);
      if(answerGrant && servicePeerBa(itlAwdlRocNowNs()))continue;
     }
    }
    if(!h->iwm_nic_lock(&h->com))break;
    const auto gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
    const auto readyTick=itlAwdlRocNowNs();
    if(!h->awdlNativeDiscoveryReady()||!n.modelCurrent(generation(),readyTick))slotReady=false;
    d.discardExpiredTx(readyTick);
    slotReady=slotReady&&e.mayTransmit(n.ticket,gp2,false);
    if(slotReady && wantUmi && serviceNativeUmi())continue;
    if(slotReady && !d.txCount)publishNativeAwWindow(gp2);
    if(slotReady&&d.txCount){
     unsigned selected=0;
     const bool firstInGrant=e.count && !e.events[e.count-1].dataSubmissions;
     const auto delay=n.selectWindow(n.startedWindow,d,gp2,readyTick,e.uid(),0,selected,firstInGrant);
     const auto &candidate=d.tx[(d.txHead+selected)%d.QueueCapacity];
     auto &visit=e.events[e.count-1];
     const bool upload=n.startedWindow.readyPeer && d.queuedPacketCurrent(candidate,readyTick) &&
        n.uploadWindowPacket(candidate,readyTick);
     using Block=ItlP2p::ListenerTimeEvent::Event;
     if(upload){
      if(delay!=0)visit.uploadBlock|=Block::Schedule;
      else visit.uploadEligible=true;
      visit.uploadChecked=true;
      visit.uploadPeerPresent|=n.startedWindow.windowPeer!=0;
      visit.uploadCommonOpen|=n.startedWindow.windowPeer && n.startedWindow.localOpen;
     }
     // Match descriptor admission before removing the frame from the BSD queue.
     const bool uploadFits=!upload || e.mayTransmit(n.ticket,gp2,false,ItlIbss::kListenerTxLifetimeUs);
     if(upload && delay==0 && !uploadFits){
      visit.uploadBlock|=Block::Submit;
      visit.uploadSubmitError=129;
     }
     if(delay==0 && uploadFits){
      const auto visitUid=e.uid();
      const auto preferred=n.nextFlowPacket(d,selected,readyTick);
      const auto &alternative=d.tx[(d.txHead+preferred)%d.QueueCapacity];
      if(preferred!=selected && n.dataVisitDelay(alternative.bytes,gp2,readyTick,0,nullptr,&alternative,false,&d)==0)selected=preferred;
      // A new data grant may be the first common TX slot since control service ran.
      const auto &txBa=h->awdlListenerContextTrace.peerLane.txBa;
      if(firstInGrant && txBa.serviceAtOpening(readyTick,n.RetargetIntervalNs) &&
         n.uploadWindowPacket(d.tx[(d.txHead+selected)%d.QueueCapacity],readyTick) &&
         servicePeerBa(readyTick,int(selected))){
       if(e.count && e.uid()==visitUid)e.events[e.count-1].uploadBlock|=Block::Setup;
       continue;
      }
      auto &packet=n.claimedTx;uint8_t id=0;
      const bool dequeued=d.takeWindowTx(selected,readyTick,packet,id);
      if(upload && !dequeued)visit.uploadBlock|=Block::Dequeue;
      if(dequeued){
       if(d.waitingPorts)h->getMainCommandGate()->commandWakeup(&d.waitingPorts,false);
       n.frameBytes=0;
       if(ItlAwdl::encodeData(packet.bytes,packet.length,n.local,d.wifiSequence,d.awdlSequence,n.frame,sizeof(n.frame),n.frameBytes)!=ItlAwdl::DataError::Ok){d.state(id,d.PrepareFailed);++d.rejected;n.stopReason=6;break;}
       n.dataPrepared=true;n.preparedServiceRevision=0;d.state(id,d.Submitted);
       const bool sent=nativeSend(8);
       if(upload && !n.lastSubmitted && e.count && e.uid()==visitUid)
        e.events[e.count-1].uploadBlock|=Block::Submit;
       // A published sequence is consumed even when its confirmed completion reports a drained tail.
       if(n.lastSubmitted){d.wifiSequence=uint16_t((d.wifiSequence+1)&4095);d.awdlSequence=uint16_t((d.awdlSequence+1)&4095);}
       n.dataPrepared=false;
       if(n.stopReason==6){d.state(id,sent?d.Drained:d.TransportFailed);break;}
       if(!sent && n.retryAckMiss){
        const auto retryTime=itlAwdlRocNowNs();
        if(!d.retryFront(packet.bytes,packet.length,packet.softwareRetries,id,retryTime,packet.at,packet.sparseQuic,packet.model,packet.windowRetry)){
         d.state(id,d.RetryExhausted);++d.failed;
        }
        continue;
       }
       if(!sent&&(n.retryAfterEnd||(n.windowMiss&&!n.lastSubmitted))){
        const auto retryTime=itlAwdlRocNowNs();
        if(!n.lastSubmitted){
         if(d.deferWindowTx(packet,id,retryTime))continue;
         if(!d.queuedPacketCurrent(packet,retryTime)){
          d.recordExpiry(packet.bytes,packet.length,packet.softwareRetries,packet.at,retryTime,d.WindowReturn,packet.sparseQuic);
          d.state(id,d.Expired);++d.rejected;continue;
         }
        }else{
         if(!d.retryFront(packet.bytes,packet.length,packet.softwareRetries,id,retryTime,packet.at,packet.sparseQuic,packet.model)){
          // The firmware receipt and idle DMA were verified in nativeSend.
          // Discard this packet and keep the link available for transport recovery.
          d.state(id,d.RetryExhausted);++d.failed;
         }
         continue;
        }
        d.state(id,d.RetryExhausted);++d.failed;n.stopReason=6;break;
       }
       d.state(id,sent?d.Drained:d.TransportFailed);
       if(!sent){n.stopReason=6;break;}
       continue;
      }
     }else if(delay!=0){if(!n.startedWindow.localOpen)++n.localWindowMisses;if(!n.startedWindow.windowPeer)++n.peerWindowMisses;d.waiting(d.Window);}
    }
   }
  }
  // Establish the requested control role before starting a full receive ROC.
  // Publish the first registered service before waiting for a full RX visit.
  const auto receiveTick=itlAwdlRocNowNs();
  // Without a home PHY, idle discovery and unscheduled peers need the full receive ROC.
  const bool dataReceive=d.open && (n.ticket.homePhy!=ItlP2p::Invalid?
   (d.txCount || (d.peerPublished && d.peerSubmitted)):
   (d.txCount && (!plannedData || n.requestWindow.delayUs!=n.NoVisit)));
  const bool rxDue=!dataReceive || n.receiveVisitDue(receiveTick,ItlP2p::ListenerTimeEvent::DataReceiveLookaheadUs);
  const uint64_t nextRxSpan=dataReceive?uint64_t(ItlP2p::ListenerTimeEvent::DataReceiveLookaheadUs)*1000:receiveSpan;
  retried149Control=retry149Control;
  if(!h->awdlScanPlan.yield&&rxDue&&!retry149Control&&!waitForDataVisit&&h->awdlSharedNativeRoleReady(true)&&receiveTick<end&&end-receiveTick>nextRxSpan &&
     !(d.txCount&&e.eventSubmissionCurrent(e.uid(),2)) && !n.awaitReceiveFeedback(d,e,receiveTick)){
   // Waiting for TX END drops the gate. Replan with the BSD queue and
   // peer clock observed after the wait before committing to another RX visit.
   if(e.count && e.events[e.count-1].phase==ItlP2p::ListenerTimeEvent::Running &&
      ItlP2p::ListenerTimeEvent::read(e.events[e.count-1].add+8)==9){
    if(!retireResidency()){n.residencyExit=decltype(n.residencyExit)::TxToRx;n.stopReason=7;break;}
    continue;
   }
   if(!acquireReceiveResidency(dataReceive)){
    if(recoverShortReceiveRefusal(receiveTick))continue;
    n.residencyExit=decltype(n.residencyExit)::AcquireRx;n.stopReason=7;break;
   }
   if(plannedData && e.count){
    auto &event=e.events[e.count-1];
    if(ItlP2p::ListenerTimeEvent::read(event.add+8)==4 && !event.planGp2){
     event.planGp2=n.requestWindow.gp2;event.planSyncGp2=n.requestWindow.syncGp2;
     event.planStreak=n.requestWindow.streak;event.planDelayUs=n.requestWindow.delayUs;
    }
   }
   if(ItlAwdl::gEngine.availabilityWindowEvent&&h->iwm_nic_lock(&h->com)){
    const auto gp2=h->iwm_read_prph(&h->com,IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock(&h->com);
    publishNativeAwWindow(gp2);
   }
  }
  uint64_t deadline;clock_interval_to_deadline(2,kMillisecondScale,&deadline);
  const auto sleep=h->getMainCommandGate()->commandSleep(&h->awdlListenerContextTrace.control,deadline,THREAD_UNINT);
  if(sleep!=THREAD_TIMED_OUT&&sleep!=THREAD_AWAKENED){n.stopReason=8;break;}
 }
 memset(&n.claimedTx,0,sizeof(n.claimedTx));
 n.stopNs=itlAwdlRocNowNs();
 if(!n.stopReason){
  if(n.stopNs+2000000ULL>=end)n.stopReason=1;
  else{
   // Capture the same gated sample that assigns reason 3, before retirement restores STA.
   n.stopStationReasons=stationReasons(&n.stopStationMacPending);
   n.stopStationFlags=h->com.sc_flags;
   n.stopReason=n.stopStationReasons?3:2;
  }
 }
 publishNativeLastStop(h,root);
 IOLog("itlwm: AWDL shared session epoch=%llu stop=%u channel=%u retune=%u station=0x%x peerFailures=%u\n",
       (unsigned long long)epoch,n.stopReason,unsigned(n.radioChannel),
       unsigned(n.retuneStage),n.stopStationReasons,d.peerFailures);
 const bool ready=n.stopReason==1&&n.bsdOpened&&n.confirmed()&&!n.controlFailed&&!n.dataFailed&&!d.failed&&!d.inputErrors&&!d.peerFailures&&d.mifService.sent&&n.dataCompleted&&d.delivered;
 n.stopping=true;
 if(gItlNativeUmi.waiting(h,epoch))itlNativeUmiQuiesce(h);
 n.dataPrepared=false;o.stop(epoch,1);h->awdlNativeDiscoveryStop();
 if(n.awWindowEvents&&ItlAwdl::gEngine.availabilityWindowEvent)
  ItlAwdl::gEngine.availabilityWindowEvent(ItlAwdl::gEngine.availabilityWindowContext,false,0,0,0,false);
 // The out-of-gate publisher alone withdraws BSD/peer state and releases its pin.
 const auto until=itlAwdlRocNowNs()+2000000000ULL;
 while((ItlSharedNativeControlBusy(h->getController())||(ready&&!d.controlRetired))&&itlAwdlRocNowNs()<until){
  uint64_t deadline;clock_interval_to_deadline(10,kMillisecondScale,&deadline);
  const auto result=h->getMainCommandGate()->commandSleep(&h->awdlListenerContextTrace.control,deadline,THREAD_UNINT);
  if(result!=THREAD_TIMED_OUT&&result!=THREAD_AWAKENED)break;
 }
 h->awdlSharedNativePublish();h->awdlNativeDiscoveryPublish();h->awdlNativeSearchPublish();
 return ready&&!ItlSharedNativeControlBusy(h->getController())&&d.closed&&d.controlRetired;
}
#endif
