// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "NativeChannel.hpp"
#include "ObservedPeerCapabilities.hpp"
#include "SharedMacResources.hpp"
#include "SharedManagementTx.hpp"
#include "ProtocolModel.hpp"
#include "BoundedControlSchedule.hpp"
#include "NativeLinkAdvertisement.hpp"
#include "SharedDataRx.hpp"
#include "NativeMifService.hpp"
#include "NativeAwWindow.hpp"
#include "SharedControlSession.hpp"
#include "PeerMulticastWindow.hpp"
#include "ListenerTimeEvent.hpp"
#include "NativeDiscoverySession.hpp"
namespace ItlAwdl {
// Metadata only: the runtime additionally proves the current ledger, station,
// queue, power lease, BSD owner and retained native-control job on every use.
struct SharedNativeDiscovery {
 ItlP2p::SharedMacResources::Ticket ticket;
 uintptr_t owner=0;uint64_t epoch=0,startNs=0,endNs=0,epochHostNs=0,modelHostNs=0;uint32_t epochGp2=0;
 uint32_t advertisedAwZeroGp2=0;uint16_t advertisedSlots=0xffff;
 uint16_t clockAwBase=0; bool systemManaged=false,retuning=false;
 uint32_t selfMetric=kElectionMetricInit;uint8_t radioChannel=6,local[6]={};bool active=false,stopping=false,roleAccepted=false,bsdOpened=false;uint16_t controlSequence=16;
 PeerTable peers={};uint32_t modelEpoch=0,nextPeerId=0;bool bootstrapSeeded=false;
 BoundedControlSchedule schedule;NativeAwWindowTracker awWindow;uint32_t awWindowEvents=0;
 uint32_t stopStationReasons=0,stopStationFlags=0;bool stopStationMacPending=false;
 enum class ResidencyExit : uint8_t { None, ScanYield, BeaconYield, TxToRx, AcquireRx };
 struct HomeBeacon {
  uint64_t sinceNs=0;
  uint32_t received=0,requests=0,beacons=0,timeouts=0;
  uint16_t intervalTu=0;
  uint64_t lastHoldNs=0,checkAtNs=0;
  uint32_t followups=0,probeRetries=0,probeErrors=0;
  uint16_t checkInterval=0;
  bool retriedProbe=false,confirmRecovery=false;
  // A probe reply is unicast. A second report before the scheduled
  // follow-up means broadcast reception still needs verification.
  void repeatProbe(uint64_t now,uint16_t interval){
   if(!interval || intervalTu || !checkAtNs || now<=lastHoldNs || now>=checkAtNs || interval!=checkInterval)return;
   checkAtNs=0;sinceNs=0;intervalTu=interval;confirmRecovery=true;
   ++requests;++followups;
  }
  // Some firmware only reports after the probe threshold. Schedule one
  // preventive return half a miss budget after that incident, even if the
  // firmware count is frozen. Never run a perpetual idle-channel poll.
  void followup(uint64_t now,bool probing){
   if(probing || intervalTu || !checkAtNs || now<checkAtNs)return;
   intervalTu=checkInterval;checkAtNs=0;lastHoldNs=now;sinceNs=0;
   ++requests;++followups;
  }
  bool retryProbe(int remaining,int initial){
   if(remaining==0 || remaining==initial){retriedProbe=false;return false;}
   if(retriedProbe || remaining<2 || remaining>(initial+1)/2)return false;
   retriedProbe=true;++probeRetries;return true;
  }
  uint32_t expected=0,early=0,rearmed=0;
  // Firmware may filter beacons or leave num_recvd_beacons unchanged across
  // separate outages. Bound home time by real elapsed time, not callback count.
  void loss(uint32_t missed,uint32_t threshold,uint32_t fwExpected,uint32_t fwReceived,
            uint16_t interval,uint64_t now,bool probing){
   if(!interval || !threshold || !now || intervalTu || probing)return;
   const uint32_t lead=(threshold+1)/2;
   if(missed<lead)return;
   const uint64_t gap=uint64_t(lead)*interval*1024000ULL;
   if(lastHoldNs && (now<=lastHoldNs || now-lastHoldNs<gap))return;
   const bool repeated=requests && fwReceived==received;
   if(repeated){
    // An unchanged pair is not evidence of a new loss until a new
    // directed probe is due. Do not extend a live probe or scan hold.
    if(fwExpected==expected && missed<=threshold)return;
    ++rearmed;
   }
   if(missed<=threshold)++early;
   checkAtNs=missed>threshold?now+gap:0;checkInterval=interval;
   expected=fwExpected;lastHoldNs=now;
   received=fwReceived;intervalTu=interval;sinceNs=0;++requests;
  }
  static constexpr uint64_t cycleNs=uint64_t(NativeSyncProfile::periodUs)*kChannelSequenceSlots*1000;
  void heard(){
   if(intervalTu){intervalTu=0;sinceNs=0;confirmRecovery=false;++beacons;}
  }
  // Start after firmware END. A repeated report about the same loss cannot extend the hold.
  bool waitAfterRetirement(uint64_t now){
   if(!intervalTu)return false;
   if(!sinceNs)sinceNs=now;
   const uint64_t interval=uint64_t(intervalTu)*1024000;
   constexpr uint64_t cycle=uint64_t(NativeSyncProfile::periodUs)*kChannelSequenceSlots*1000;
   // Include one extra TBTT only on a repeated incident. The cap
   // is independent of repeated firmware reports and timer retries.
   const auto limit=confirmRecovery?2*interval:interval;
   if(now<sinceNs || now-sinceNs<(limit<cycle?limit:cycle))return true;
   confirmRecovery=false;
   intervalTu=0;sinceNs=now;++timeouts;return false;
  }
 } homeBeacon;
 ResidencyExit residencyExit=ResidencyExit::None;
 uint32_t idleMifAdvances=0,stopReason=0,controlDeferrals=0,slotWaits=0,peerWindowMisses=0,localWindowMisses=0;uint64_t stopNs=0;
 uint32_t controlCompleted=0,controlFailed=0,dataCompleted=0,dataFailed=0,rxIngress=0,rxNormalized=0;
 SharedRxTcpTrace rxTcpTrace;
 uint8_t frame[2304]={},rx[kAwdlDataMax+10]={};size_t frameBytes=0;bool dataPrepared=false;
 uint32_t idlePeerMifAdvances=0;
 uint32_t tailAcked=0,tailRetry=0,failedQueue=0,failedStatus=0,failedError=0,failedIndex=0;
 struct FailedTxProof {
  uint64_t submittedNs=0,completedNs=0,flushNs=0;
  uint32_t uid=0,responseBytes=0,flags=0;
 } failedTxProof;
 void noteTxFailure(const ItlP2p::SharedManagementTx &r){
  failedQueue=r.owner.queue;failedStatus=r.status;failedError=r.error;failedIndex=r.owner.index;
  failedTxProof={r.submittedNs,r.completedNs,r.flushSubmittedNs,r.residencyUid,r.responseBytes,
   unsigned(r.owner.pending)|(unsigned(r.reclaimed!=0)<<1)|(unsigned(r.baRetired)<<2)|
   (unsigned(r.prefixRetired)<<3)|(unsigned(r.baAcknowledged)<<4)|(unsigned(r.residencyRevoked)<<5)};
 }
 NativeMifService serviceSnapshot,pendingService;uint64_t preparedServiceRevision=0;
 bool paramsPrepared=false,windowMiss=false,lastSubmitted=false,retired=false,retryAfterEnd=false,retryAckMiss=false;uint32_t drainedData=0;uint32_t requestedPeriod=NativeSyncProfile::advertisementPeriod,submitStatus=UINT32_MAX;
 struct ControlPeerClock {uint8_t address[6];uint16_t slots;uint32_t zeroGp2,syncGp2;};
 static_assert(sizeof(ControlPeerClock)==16,"control clock ABI");
 struct Record {uint8_t wire[2304]={},response[64]={};uint32_t bytes=0,kind=0,status=0,error=0,uid=0,slot=0,reclaimed=0,inWindow=0;uint8_t responseBytes=0,channel=0;uint16_t requestedRate=0;uint8_t completionAck=0,sparseQuic=0;uint64_t offeredNs=0,windowNs=0,submittedNs=0,completedNs=0;};
 static constexpr unsigned RecordCapacity=ItlP2p::ListenerTimeEvent::Capacity;
 uint32_t lastTcpFlow[NativeDiscoverySession::PeerCapacity]={};
 uint64_t transferAtNs=0,bulkRetryNs=0,uploadBulkRetryNs=0;
 uint64_t receiveServiceAtNs=0,uploadServiceAtNs=0;uint32_t scanReceiveDeferrals=0,scanUploadDeferrals=0;
 // The peer can take several AW cycles to answer a request after its final TCP ACK.
 struct ReplyWait {
  uint64_t offered=0,acked=0;
  uint32_t ports=0,tail=0;
  uint8_t peer[6]={},channel=0;
  bool opening=false;
  bool current(uint64_t now)const{
   return offered && now>=offered && now-offered<(opening?2*UploadFeedback::CycleNs:RetargetIntervalNs);
  }
  void observe(const uint8_t *eth,bool rx,unsigned payload,uint64_t now,uint8_t radio,bool clientHello=false){
   const auto *tcp=eth+54;
   const auto *mac=rx?eth+6:eth;
   const auto tuple=quicPorts(eth,rx);
   if(uint16_t(tuple)!=8770)return;
   const bool same=current(now) && ports==tuple && !memcmp(peer,mac,6);
   if(tcp[13]&7){if(same)offered=0;return;}
   if(rx){
    if(!same)return;
    if(payload){offered=0;return;}
    const auto ack=(uint32_t(dataBe16(tcp+8))<<16)|dataBe16(tcp+10);
    if(!acked && (tcp[13]&16) && ack==tail){acked=now;channel=radio;}
   }else if(payload && (same || ((payload>=1024 || clientHello) && !(acked && current(now))))){
    const auto end=((uint32_t(dataBe16(tcp+4))<<16)|dataBe16(tcp+6))+payload;
    if(same && int32_t(end-tail)<=0)return;
    opening=payload<1024 && (clientHello || (same && opening));
    offered=now;acked=0;ports=tuple;tail=end;memcpy(peer,mac,6);
   }
  }
 } reply;
 // A SYN can get its answer before TX completion. Arm at descriptor publication.
 struct SynWait {
  uint64_t sent=0;
  uint32_t model=0,ports=0,expectedAck=0;
  uint8_t peer[6]={},channel=0;
  bool connected=false;
  bool current(uint32_t epoch,uint64_t now)const{
   return sent && model==epoch && now>=sent && now-sent<UploadFeedback::CycleNs;
  }
 } synWait[NativeDiscoverySession::PeerCapacity];
 // Mixed frame history can wrap between samples. Keep SYN headers so a
 // returned timestamp can identify the attempt and its window scale option.
 struct SynHeader {
  uint64_t submittedNs=0;
  uint8_t peer[6]={},channel=0,length=0,tcp[60]={};
 };
 static_assert(sizeof(SynHeader)==80,"SYN sample layout");
 static constexpr unsigned SynHistory=32;
 SynHeader synHeaders[SynHistory];
 uint32_t synSubmitted=0;
 uint32_t synWaitStarts=0,synWaitReplies=0;
 uint32_t replyReservations=0,tcpCreditWaits=0,tcpCreditAdmissions=0,alignedUploadControls=0;
 uint64_t feedbackHoldStartNs=0;uint32_t tcpUploadHolds=0,tcpPayloadProgress=0,feedbackHolds=0,heldFeedbackAcked=0,receiveReservations=0;
 uint32_t shortRefills=0,shortRefillAcked=0,uploadCooldownResets=0;
 uint32_t feedbackRecoveries=0,extendedControlPlans=0,shortTcpQosAcked=0,shortTcpBaAcked=0;
 uint64_t refusedWaitNs=0;
 uint32_t refusedBeforeStart=0,refusedControl=0;
 uint32_t bulkStartRefusals=0,residentUploadFrames=0,feedbackAcked=0,stableSlotFrames=0;
 uint64_t residentUploadAckBytes=0,dataOnlyUploadAckBytes=0;
 uint64_t alternateLastScheduleNs=0,alternateLastRxNs=0,discoveryReturnNs=0;
 uint64_t radioRetunedNs=0,alternateUploadAckNs=0;
 enum class RetuneStage : uint8_t {
  Idle, PermissionDenied, RetiringVisit, StationBusy, PeerScheduleChanged,
  SuspendingStation, FirmwareMove, RestoringStation, Moved
 };
 RetuneStage retuneStage=RetuneStage::Idle;
 bool heldUploadForDiscovery=false;
 struct RetuneChecks {
  uint32_t maskUnavailable=0,peerTimingMissing=0,insufficientOverlap=0,choiceChanged=0,queueEmpty=0,measuredMoves=0;
  uint32_t homeOverlapUs=0,candidateOverlapUs=0,keptUploadBa=0;
  uint16_t candidateMask=0;
  enum class ReturnReason : uint8_t { None, FlowEnded, WidthLost, Slower, ScheduleChanged, Service, Deadline, NoLiveSchedule };
  uint8_t candidate=0,policyChannel=0;
  ReturnReason returnReason=ReturnReason::None,lastReturnReason=ReturnReason::None;
  uint32_t keptProductive=0;
 } retuneChecks;
 uint8_t transferPeer[6]={};
 static constexpr unsigned BulkTransferBytes=16*1024;
 // Compare one flow and direction over complete advertised channel cycles.
 struct UploadFeedback {
  uint32_t feedbackCycle=0,cycleTxBytes=0,cycleRxPackets=0;
  bool previousCycleBusy=false,earlyUpload=false;
  static constexpr uint64_t CycleNs=uint64_t(NativeSyncProfile::periodUs)*kChannelSequenceSlots*1000;
  static constexpr unsigned MinReturnPackets=4;
  bool recentlyBusy(uint64_t elapsed)const{
   const uint32_t cycle=uint32_t(elapsed/CycleNs);
   const bool busy=cycleTxBytes>=BulkTransferBytes && cycleRxPackets>=MinReturnPackets;
   return (cycle==feedbackCycle && (busy || previousCycleBusy)) || (cycle-feedbackCycle==1 && busy);
  }
  void observeFeedback(bool tx,uint32_t bytes,uint64_t elapsed){
   const auto cycle=uint32_t(elapsed/CycleNs);
   if(cycle!=feedbackCycle){
    previousCycleBusy=cycle==feedbackCycle+1 && cycleTxBytes>=BulkTransferBytes && cycleRxPackets>=MinReturnPackets;
    feedbackCycle=cycle;cycleTxBytes=cycleRxPackets=0;
   }
   if(tx){if(cycleTxBytes<BulkTransferBytes)cycleTxBytes+=bytes;}
   else if(bytes && bytes<1024 && cycleRxPackets<MinReturnPackets)++cycleRxPackets;
   earlyUpload=previousCycleBusy && cycleTxBytes>=BulkTransferBytes && cycleRxPackets>=MinReturnPackets;
  }
 };
 struct TransferChannelTrial : UploadFeedback {
  enum Phase : uint8_t { Idle, Baseline, Ready, Measuring, KeepAlternate, Keep6 };
  uint64_t sampleStartNs=0,sinceNs=0;uint8_t alternate=0;
  uint32_t ports=0,bytes6=0,alternateBytes=0,bulkSubmissions=0,bulkAcked=0;
  Phase phase=Idle;
  bool quic=false,outbound=false,uploadBaseline=false;
  // sharingd may pipeline bulk before its observed 45 s ASK timeout.
  static constexpr uint64_t UploadWarmupNs=45000000000ULL;

  // QUIC feedback is encrypted. This qualifies sustained bidirectional traffic,
  // not application acceptance. A quiet return path retains the timeout fallback.
  void uploadActivity(uint8_t channel,uint32_t pair,bool tx,uint32_t bytes,uint64_t now){
   if(channel!=6 || !outbound || !quic || ports!=pair || uploadBaseline || earlyUpload ||
      (phase!=Baseline && phase!=Ready) || now<sinceNs)return;
   observeFeedback(tx,bytes,now-sinceNs);
  }

  void sample(uint8_t channel,uint32_t pair,bool udp,bool tx,uint32_t payload,uint64_t now){
   if(phase==Idle && channel==6){
    phase=Baseline;sinceNs=now;ports=pair;quic=udp;outbound=tx;
   }
   if(ports!=pair || quic!=udp || outbound!=tx || now<sinceNs)return;
   if(tx)uploadActivity(channel,pair,true,payload,now);
   if(outbound && channel==6 && phase==Ready && !uploadBaseline && (earlyUpload || now-sinceNs>=UploadWarmupNs)){
    uploadBaseline=true;phase=Baseline;sinceNs=now;bytes6=0;
   }
   const auto elapsed=now-sinceNs;
   if(phase==Baseline && channel==6){
    if(!bytes6 && elapsed>=CycleNs)sinceNs=now;
    if(now-sinceNs<CycleNs)bytes6+=payload;
   }
   // Start the comparison at the first matching payload. Bound the wait for a silent peer.
   if(phase==Measuring && channel==alternate){
    if(!sampleStartNs && elapsed<2*CycleNs)sampleStartNs=now;
    if(sampleStartNs && now-sampleStartNs<CycleNs)alternateBytes+=payload;
   }
  }

  void evaluate(uint8_t channel,uint64_t now){
   if(now<sinceNs)return;
   const auto elapsed=now-sinceNs;
   if(phase==Baseline && channel==6 && elapsed>=CycleNs && bytes6)phase=Ready;
   if(phase==Measuring && channel==alternate && (sampleStartNs?now-sampleStartNs>=CycleNs:elapsed>=2*CycleNs))
    phase=alternateBytes>bytes6?KeepAlternate:Keep6;
  }

  void moved(uint8_t channel,uint64_t now){
   if(channel!=6 && (phase==Baseline || phase==Ready)){
    phase=Measuring;alternate=channel;sinceNs=now;sampleStartNs=0;alternateBytes=0;bulkSubmissions=bulkAcked=0;
   }else if(channel==6 && (phase==Measuring || phase==KeepAlternate)){
    // A residency fallback does not compare throughput. Rebuild the channel-6
    // baseline before trying a currently advertised alternative again.
    phase=Baseline;sinceNs=now;bytes6=0;sampleStartNs=0;
   }
  }
 } transferChannelTrial;

 struct TransferRate {
  uint8_t channel=0,step=0,successes=0,failures=0;
  bool unsupported=false;
  uint8_t plcp() const {const uint8_t values[]={13,5,9};return unsupported?0:values[step];}
  uint8_t htStep=4,htMask=0,htSuccess=0,htFailure=0;
  uint8_t htUnexpected=0,wideSamples=0,wideFailures=0;
  uint8_t wideMcs=listenerVhtFloor,wideLimit=0;
  uint8_t wideIndex(uint8_t tableMax,uint8_t peerMax,uint8_t &requested){
   // The peer can narrow its capabilities while the firmware table stays installed.
   const uint8_t limit=peerMax<tableMax?peerMax:tableMax;
   if(limit!=wideLimit){
    wideLimit=limit;
    wideSamples=wideFailures=0;
    if(!limit && wideMcs)wideMcs=listenerVhtFloor;
    else if(limit && wideMcs>limit)wideMcs=limit;
   }
   requested=limit?wideMcs:0;
   if(!tableMax)return 0;
   return requested?tableMax-requested:tableMax-listenerVhtFloor+1;
  }
  void wideReceipt(uint8_t requested,uint32_t actual){
   // Ignore members still in flight from the previous rate. Zero actual denotes a missed ACK.
   if(!wideLimit || requested!=wideMcs)return;
   const bool success=requested ? listenerVht80Two(actual) && (actual&15u)==requested : listenerSisoHt(actual);
   if(!success)++wideFailures;
   if(++wideSamples<64)return;
   if(wideMcs && wideFailures*5>wideSamples)
    wideMcs=wideMcs==listenerVhtFloor?0:wideMcs-1;
   else if(wideMcs<wideLimit && wideFailures*20<wideSamples)
    wideMcs=wideMcs?wideMcs+1:listenerVhtFloor;
   wideSamples=wideFailures=0;
  }
  bool htDisabled=false,htRecovery=false;
  uint16_t request(uint8_t ch,uint8_t mask=0){
   if(channel!=ch){*this={};channel=ch;step=ch>14?2:1;}
   if(unsupported || htDisabled || !mask)return plcp();
   if(mask!=htMask){
    htMask=mask;htSuccess=htFailure=htUnexpected=0;
    while(htStep && !(mask&(1u<<htStep)))--htStep;
    while(!(mask&(1u<<htStep)))++htStep;
   }
   return listenerHtBit|htStep;
  }
  void sampleHt(bool acked,bool unexpected=false){
   if(unexpected)++htUnexpected;
   if(acked)++htSuccess;else ++htFailure;
   const unsigned samples=htSuccess+htFailure;
   if(samples<64)return;
   if(htUnexpected*5>samples){
    htDisabled=htRecovery=true;
   }else if(htFailure*5>samples){
    int next=int(htStep)-1;
    while(next>=0 && !(htMask&(1u<<next)))--next;
    if(next>=0)htStep=uint8_t(next);
    else htDisabled=htRecovery=true;
   }else if(htFailure*20<samples){
    unsigned next=htStep+1;
    while(next<8 && !(htMask&(1u<<next)))++next;
    if(next<8)htStep=uint8_t(next);
   }
   htSuccess=htFailure=htUnexpected=0;
   if(htRecovery)successes=failures=0;
  }
  void htReceipt(uint16_t requested,uint32_t actual){
   // An acknowledged firmware retry trains the selected rate without revoking BA.
   sampleHt(actual==requested,actual!=requested && !listenerSisoHt(actual) && actual!=13 && actual!=5 && actual!=9);
  }
  void sample(bool acked){
   // Use the same completion window and loss thresholds as Forbidden's IWX path.
   if(acked)++successes;else ++failures;
   const unsigned samples=successes+failures;
   if(samples<64)return;
   // A clean window of confirmed OFDM deliveries permits another negotiated HT trial.
   if(htRecovery && failures*20<samples){htDisabled=htRecovery=false;htSuccess=htFailure=htUnexpected=0;}
   if(failures*5>samples && step>0)--step;
   else if(failures*20<samples && step<2)++step;
   successes=failures=0;
  }
 } transferRate;
 struct HtReceipts {
  uint32_t wideRequested=0,wideReported=0,wideBaReported=0,wideFallback=0;
  uint32_t mcs[8]={},other=0,missed=0,lastOtherRate=0,lastOtherQueue=0;
 } htReceipts;
 // Compare equal wall-clock intervals on one QUIC tuple and in one direction.
 struct TransferChannelComparison {
  static constexpr uint64_t Span=2*UploadFeedback::CycleNs;
  uint64_t start=0,vetoSince=0;
  uint32_t bytes=0,homeBytes=0,trialBytes=0;
  NativeChannelMask slower;
  // Per primary channel: zero is untried, one is tried without useful round-trip evidence.
  uint32_t sampledBytes[256]={};
  uint8_t trialChannel=0,slowerChannel=0;
  enum ProbeDecision : uint8_t { NoUpload, NeedHomeSample, HomePreferred, NeedBacklog, ServiceBusy, ProbeSelected, AlreadySampled };
  ProbeDecision firstDecision=NoUpload;
  bool measuring=false,homeSample=false,roundTrip=false,firstUploadProbe=false;
  uint32_t roundTripUs=0,roundTripBytes=0,departureHomeBytes=0;

  void reset(){static constexpr TransferChannelComparison empty{};*this=empty;}

  void finish(uint32_t sample,uint64_t now){
   trialBytes=sample;measuring=false;
   sampledBytes[trialChannel]=roundTrip && sample?sample:1;
   if(!roundTrip)roundTripUs=roundTripBytes=0;
   if(trialBytes<=homeBytes){
    slower.set(trialChannel,true);slowerChannel=trialChannel;
    if(!vetoSince)vetoSince=now;
   }
  }

  void advance(unsigned channel,uint64_t now,uint32_t acked){
   if(roundTrip){
    if(now<start)return;
    if(channel==trialChannel){
     bytes+=acked<UINT32_MAX-bytes?acked:UINT32_MAX-bytes;
     return;
    }
    // First returning bulk packet closes the excursion. An idle poll cannot certify reacquisition.
    if(channel!=149 || !acked || now==start)return;
    const uint64_t elapsed=now-start;
    roundTripUs=elapsed/1000>UINT32_MAX?UINT32_MAX:uint32_t(elapsed/1000);
    roundTripBytes=bytes;
    const uint64_t equivalent=uint64_t(bytes)*Span/elapsed;
    // Price the excursion against its departure; a silent return is only provisional.
    homeBytes=departureHomeBytes;homeSample=false;
    finish(equivalent>UINT32_MAX?UINT32_MAX:uint32_t(equivalent),now);
    roundTrip=false;start=0;bytes=0;
   }
   if(channel==149){
    if(!start){if(!acked)return;start=now;}
    if(now<start)return;
    const auto elapsed=now-start;
    if(elapsed>=Span){
     homeSample=elapsed<2*Span;homeBytes=homeSample?bytes:0;
     start+=elapsed/Span*Span;bytes=0;
    }
    // Retest after the home rate falls below the last alternative. A silent
    // or superseded trial has no comparable rate, so its veto also ages out.
    if(vetoSince && homeSample && now>=vetoSince && now-vetoSince>=NativeDiscoverySession::TransferFlowLifetimeNs &&
       (trialChannel!=slowerChannel || !trialBytes || homeBytes<trialBytes)){
     for(unsigned ch=1;ch<256;++ch)
      if(slower.has(ch) && sampledBytes[ch]<BulkTransferBytes)sampledBytes[ch]=0;
     slower={};slowerChannel=0;vetoSince=0;
    }
    bytes+=acked;
   }else if(measuring && channel==trialChannel && now>=start){
    if(now-start<Span)bytes+=acked;
    else finish(bytes,now);
   }
  }
  bool productiveExcursion(unsigned channel,uint64_t now,uint64_t lastTrialAckNs)const{
   if(!roundTrip || trialChannel!=channel || now<=start || bytes<BulkTransferBytes ||
      !lastTrialAckNs || now<lastTrialAckNs || now-lastTrialAckNs>=UploadFeedback::CycleNs)return false;
   return uint64_t(bytes)*Span/(now-start)>homeBytes;
  }
  void checkUploadReturn(uint64_t now,uint64_t returnedNs){
   // A working alternate can be followed by a home visit that never ACKs a file frame.
   // That visit has its own measured zero baseline after a full comparison interval.
   if(!roundTrip || !returnedNs || returnedNs<start || now<returnedNs || now-returnedNs<Span || bytes<BulkTransferBytes)return;
   // A later home ACK can still price this excursion, including the entire idle return.
   homeSample=true;homeBytes=0;
  }
  void backlogged(unsigned channel,uint64_t now){
   // A short winning trial can precede a sustained queue stall on the same channel.
   if(!measuring && homeSample && channel==trialChannel && trialBytes>homeBytes && !slower.has(channel)){
    start=now;bytes=0;measuring=true;
   }
  }
  void moved(unsigned from,unsigned to,uint64_t now,uint64_t departure=0){
   if(roundTrip && from==trialChannel && to==149){homeSample=false;return;}
   measuring=from==149 && to!=149 && homeSample;
   roundTrip=measuring && departure && departure<=now;
   start=roundTrip?departure:(measuring?now:0);bytes=0;
   if(measuring){
    departureHomeBytes=homeBytes;
    trialChannel=uint8_t(to);trialBytes=0;
    if(!sampledBytes[trialChannel])sampledBytes[trialChannel]=1;
   }
   if(to==149)homeSample=false;
  }
 };
 struct TransferFlow {
  uint64_t at=0;
  uint32_t ports=0,tail=0,bytes=0;
  uint8_t peer[6]={};
  bool quic=false,sharesDiscoveryChannel=false,tcpInbound=false,quicLocalSeen=false,quicReopening=false;
  uint64_t quicReplyNs=0,quicInitialOfferedNs=0;
  uint8_t bulkRxChannel=0;
  uint64_t lastBulkRxNs=0,sparseReceiveNs=0,extraGrantNs=0;
  uint32_t extraGrantGp2=0,extraGrantZero=0;
  uint8_t extraGrantChannel=0;
  uint32_t uploadAckBytes=0,wideRxBytes=0,ackedTcpTail=0;
  uint32_t rxLastRate=0,rxHt=0,rxHt40=0,rxVht=0,rxVht80=0,rxVht80Two=0,rxOtherRate=0,rxAmpdu=0;
  uint64_t wideFirstAckNs=0,homeUploadStartNs=0,homeUploadAckNs=0,homeUploadReturnNs=0;
  uint32_t peerTcpAck=0,homeUploadBytes=0;
  // Only an ACK delivered on this flow can establish a cumulative RX gap.
  uint64_t rxGapAckNs=0,txFeedbackNs=0;
  bool uploadFeedbackCurrent(uint64_t now)const{
   const uint32_t pending=ackedTcpTail-peerTcpAck;
   return !quic && !tcpInbound && uint16_t(ports)==8770 && uploadAckBytes>=BulkTransferBytes &&
     pending && pending<0x80000000u && txFeedbackNs && now>=txFeedbackNs &&
     now-txFeedbackNs<UploadFeedback::CycleNs;
  }
  bool tcpGapCurrent(uint64_t now)const{
   const uint32_t gap=tail-ackedTcpTail;
   return tcpInbound && !quic && uint16_t(ports)==8770 && bytes>=BulkTransferBytes &&
      gap && gap<0x80000000u && rxGapAckNs && now>=rxGapAckNs &&
      now-rxGapAckNs<3*UploadFeedback::CycleNs;
  }
  UploadFeedback wideFeedback,downloadFeedback;
  TransferChannelComparison comparison;
  void reset(){static constexpr TransferFlow empty{};*this=empty;}
  void moved(unsigned from,unsigned to,uint64_t now,uint64_t departure,bool scheduledReturn){
   homeUploadStartNs=homeUploadAckNs=homeUploadReturnNs=0;homeUploadBytes=0;
   uint64_t start=0;
   if(scheduledReturn && from==149){
    if(wideRxBytes>=BulkTransferBytes)start=lastBulkRxNs>departure?lastBulkRxNs:departure;
    else if(uploadAckBytes>=BulkTransferBytes && (quic || !tcpInbound))start=departure;
   }
   rxGapAckNs=txFeedbackNs=0;
   comparison.moved(from,to,now,start);
  }
  void noteReceiveGap(unsigned channel,uint64_t now){
   if(bulkRxChannel!=channel || !lastBulkRxNs || now<lastBulkRxNs)return;
   const uint64_t gap=now-lastBulkRxNs;
   if(gap>=UploadFeedback::CycleNs/4 && gap<UploadFeedback::CycleNs)sparseReceiveNs=now;
  }
  void noteHomeUpload(unsigned bytes,uint64_t now){
   if(!homeUploadStartNs || now<homeUploadStartNs || now-homeUploadStartNs>=TransferChannelComparison::Span){
    homeUploadStartNs=now;homeUploadBytes=0;
   }
   homeUploadBytes+=bytes;
   if(homeUploadBytes>=BulkTransferBytes){
    homeUploadAckNs=now;homeUploadStartNs=0;
   }
  }
  bool homeCarriesTransfer(uint64_t now)const{
   const auto span=TransferChannelComparison::Span;
   // Firmware delivery and the peer's return packet may straddle a sample boundary.
   if(uploadAckBytes>=BulkTransferBytes && homeUploadAckNs && homeUploadReturnNs &&
      now>=homeUploadAckNs && now-homeUploadAckNs<span && now>=homeUploadReturnNs && now-homeUploadReturnNs<span)return true;
   return downloadFeedback.recentlyBusy(now) ||
     (quic && wideFirstAckNs && now>=wideFirstAckNs && wideFeedback.recentlyBusy(now-wideFirstAckNs));
  }
  bool comparable()const{return wideRxBytes>=BulkTransferBytes || uploadAckBytes>=BulkTransferBytes;}
  bool wideReady()const{return !quic || wideRxBytes>=BulkTransferBytes || wideFeedback.earlyUpload || comparison.start;}
 } transferFlows[4];
 uint32_t retainedQuic=0,evictedQuic=0,unknownShortTx=0;
 unsigned transferFlowIndex=0;
 // Kept outside the mixed TX ring so data completion never shifts per-peer diagnostics.
 static constexpr unsigned ControlClockCapacity=64;
 struct ControlClocks {
  uint64_t submittedNs=0,completedNs=0,serviceRevision=0;
  uint32_t gp2=0,status=0,error=0;
  uint16_t sequence=0,companionPort=0;
  uint8_t count=0,channel=0,kind=0,reserved=0;
  ControlPeerClock peers[kMaxPeers]={};
 };
 static_assert(offsetof(ControlClocks,peers)==44,"control clock header ABI");
 ControlClocks controlClocks[ControlClockCapacity];
 Record records[RecordCapacity];unsigned count=0;uint32_t recordsDropped=0;
 bool extendedScope()const{return endNs>startNs&&endNs-startNs>nativeReceiveLimit(false);}
 ObservedPeerCapabilities transferHt;
 uint8_t configuredMaster=0,requestedParent[6]={};
 uint64_t coldSynFirstNs=0,coldSynLastNs=0;
 uint8_t coldSynPeer[6]={};
 void noteColdSynAck(const NativeDiscoverySession::Packet &packet,uint64_t now){
  if(!systemManaged || epoch!=1 || airDropTcpHeaderFlags(packet)!=2 || dataBe16(packet.bytes+56)!=8770)return;
  // sharingd discovery rounds last five seconds. Start a new series after two missed rounds.
  if(!coldSynLastNs || now<coldSynLastNs || now-coldSynLastNs>10000000000ULL || memcmp(coldSynPeer,packet.bytes,6)){
   memcpy(coldSynPeer,packet.bytes,6);coldSynFirstNs=now;
  }
  coldSynLastNs=now;
 }
 uint64_t ackedUnicast149Bytes=0;
 bool wide80=false,wideRefused=false,preferWideDiscovery=false;
 bool begin(const ItlP2p::SharedMacResources::Ticket &t,uintptr_t object,uint64_t e,
            const uint8_t source[6],uint64_t now,uint64_t end,bool extended=false){
  if(active||!t.valid()||t.role!=6||!t.separate||!object||!e||e>UINT32_MAX||!dataUnicast(source)||
     !now||end<=now||end-now>nativeReceiveLimit(extended))return false;
  ticket=t;owner=object;epoch=e;startNs=now;endNs=end;memcpy(local,source,6);
  coldSynFirstNs=coldSynLastNs=0;advertisedSlots=0xffff;advertisedAwZeroGp2=0;configuredMaster=0;memset(requestedParent,0,sizeof(requestedParent));ackedUnicast149Bytes=0;transferHt={};clockAwBase=0;systemManaged=retuning=wide80=wideRefused=preferWideDiscovery=false;
  selfMetric=kElectionMetricInit;epochHostNs=modelHostNs=0;epochGp2=0;modelEpoch=uint32_t(e);nextPeerId=0;bootstrapSeeded=false;peerTableReset(peers);schedule={};awWindow={};awWindowEvents=0;
  stopping=roleAccepted=bsdOpened=dataPrepared=paramsPrepared=windowMiss=lastSubmitted=retired=false;serviceSnapshot={};pendingService={};preparedServiceRevision=0;requestedPeriod=NativeSyncProfile::advertisementPeriod;submitStatus=UINT32_MAX;
  memset(lastTcpFlow,0,sizeof(lastTcpFlow));rxTcpTrace.total=rxTcpTrace.exceptionTotal=rxTcpTrace.expiryReleased=rxTcpTrace.expiryRuns=rxTcpTrace.expiryMissing=rxTcpTrace.gapTotal=0;
  memset(rxTcpTrace.previous,0,sizeof(rxTcpTrace.previous));htReceipts={};transferAtNs=alternateLastScheduleNs=alternateLastRxNs=discoveryReturnNs=0;radioRetunedNs=alternateUploadAckNs=0;transferRate={};
  retuneStage=RetuneStage::Idle;heldUploadForDiscovery=false;retuneChecks={};transferChannelTrial={};bulkRetryNs=uploadBulkRetryNs=0;
  refusedWaitNs=refusedBeforeStart=refusedControl=0;
  shortTcpQosAcked=shortTcpBaAcked=feedbackRecoveries=extendedControlPlans=0;shortRefills=shortRefillAcked=uploadCooldownResets=0;bulkStartRefusals=residentUploadFrames=feedbackAcked=stableSlotFrames=0;residentUploadAckBytes=dataOnlyUploadAckBytes=0;
  receiveServiceAtNs=uploadServiceAtNs=0;scanReceiveDeferrals=scanUploadDeferrals=0;
  tcpCreditWaits=tcpCreditAdmissions=alignedUploadControls=0;
  for(auto &wait:synWait)wait={};
  for(auto &header:synHeaders)header={};
  synSubmitted=synWaitStarts=synWaitReplies=0;
  reply={};replyReservations=0;feedbackHoldStartNs=0;tcpUploadHolds=tcpPayloadProgress=feedbackHolds=heldFeedbackAcked=receiveReservations=0;
  for(auto &flow:transferFlows)flow.reset();
  retryAfterEnd=retryAckMiss=false;drainedData=0;tailAcked=tailRetry=failedQueue=failedStatus=failedError=failedIndex=0;failedTxProof={};requestWindow={};startedWindow={};
  stopStationReasons=stopStationFlags=0;stopStationMacPending=false;
  homeBeacon={};residencyExit=ResidencyExit::None;
  memset(controlClocks,0,sizeof(controlClocks));
  idleMifAdvances=idlePeerMifAdvances=stopReason=controlDeferrals=slotWaits=peerWindowMisses=localWindowMisses=0;stopNs=0;
  controlCompleted=controlFailed=dataCompleted=dataFailed=rxIngress=rxNormalized=count=recordsDropped=0;controlSequence=16;frameBytes=0;
  static_assert(__is_trivially_copyable(Record),"record reset must not release resources");
  for(auto &r:records)memset(&r,0,sizeof(r));active=true;return true;
 }
 // Shift by whole 16-slot tables so the next channel, AW number, queued
 // packets and peer model stay on the same timeline. Called under the HAL gate.
 static constexpr uint32_t clockStepUs=2048*NativeSyncProfile::periodUs;
 bool systemClockRenewalDue(uint64_t now)const{
  return systemManaged && epochHostNs && now>=epochHostNs && now<endNs &&
   ((confirmed() && endNs-epochHostNs<kNativeReceiveValidationNs) ||
    now-epochHostNs>=uint64_t(clockStepUs+4096)*1000);
 }
 bool renewSystemClock(uint32_t gp2,uint64_t now){
  if(!systemManaged||!roleAccepted||!epochHostNs||now<epochHostNs||now>=endNs||stopping)return false;
  const uint64_t age=(now-epochHostNs)/1000;
  const uint32_t elapsed=gp2-epochGp2;
  if((elapsed>age?elapsed-age:age-elapsed)>2048)return false;
  // A late role start can leave less time than the first whole-table renewal.
  if(confirmed() && endNs-epochHostNs<kNativeReceiveValidationNs){
   if(epochHostNs>UINT64_MAX-kNativeReceiveValidationNs)return false;
   endNs=schedule.endNs=epochHostNs+kNativeReceiveValidationNs;
   return true;
  }
  if(elapsed<clockStepUs||age<clockStepUs)return false;
  const uint64_t anchor=now-uint64_t(elapsed-clockStepUs)*1000;
  if(anchor>UINT64_MAX-kNativeReceiveValidationNs)return false;
  epochHostNs=anchor;epochGp2+=clockStepUs;
  clockAwBase+=uint16_t(clockStepUs/(NativeSyncProfile::awPeriod*1024));
  if(awWindow.initialized){
   if(awWindow.lastSlot>=2048)awWindow.lastSlot-=2048;
   else awWindow.initialized=false;
  }
  endNs=schedule.endNs=anchor+kNativeReceiveValidationNs;
  return true;
 }
 bool matches(uintptr_t object,const uint8_t source[6],uint32_t generation,uint64_t dma,uint64_t now)const{
  return active&&!stopping&&object==owner&&source&&!memcmp(source,local,6)&&
   generation==ticket.generation&&dma==ticket.dmaEpoch&&now>=startNs&&now<endNs;
 }
 bool confirmed()const{
  const unsigned psf=schedule.psf-unsigned(schedule.pending&&schedule.inFlight==BoundedControlSchedule::Psf);
  const unsigned mif=schedule.mif-unsigned(schedule.pending&&schedule.inFlight==BoundedControlSchedule::Mif);
  return roleAccepted&&psf&&mif&&controlCompleted>=2&&!controlFailed;
 }
 bool observe(const uint8_t *wire,size_t bytes,uint32_t gp2,uint64_t now){
  if(!active||stopping||now>=endNs||now<modelHostNs)return false;
  const bool reacquire=modelHostNs && now-modelHostNs>uint64_t(kPeerTimeoutUs)*1000;
  if(ingestAdvertisement(peers,local,wire,bytes,gp2,true,reacquire)!=IngestResult::Accepted)return false;
  if(reacquire && ++modelEpoch==0){stopping=true;return false;}
  auto *p=peerTableFind(peers,wire+10);
  if(!p->diagnosticId){if(nextPeerId==UINT32_MAX){stopping=true;return false;}p->diagnosticId=++nextPeerId;}
  if(transferRecent(now) && !memcmp(p->address,transferPeer,6))transferHt.observe(wire,bytes,transferPeer,ticket.generation,now);
  modelHostNs=now;return true;
 }
 bool importBootstrap(const ItlP2p::SharedControlSession &c,uint64_t now){
  if(!active||stopping||bootstrapSeeded||roleAccepted||modelHostNs||nextPeerId||now<startNs||now>=endNs||
     c.active||!c.nativeIdentity||c.reason||c.count<2||!c.schedule.psf||!c.schedule.mif||c.schedule.completed!=c.count||
     c.resourceSerial!=ticket.serial||c.generation!=ticket.generation||c.dma!=ticket.dmaEpoch||now>=c.endNs||c.schedule.endNs!=c.endNs||
     memcmp(c.peerLocal,local,6)||!c.peerModel.count||c.peerModel.count>kMaxPeers||!c.peerNextId||
     !c.peerLastNs||c.peerLastNs>startNs||now-c.peerLastNs>uint64_t(kPeerTimeoutUs)*1000)return false;
  for(unsigned i=0;i<c.peerModel.count;++i)
   if(!c.peerModel.peers[i].diagnosticId||c.peerModel.peers[i].diagnosticId>c.peerNextId)return false;
  // Carry real observations across the same ticket, without refreshing their clocks or accepting a role.
  peers=c.peerModel;nextPeerId=c.peerNextId;modelHostNs=c.peerLastNs;bootstrapSeeded=true;return true;
 }
 bool modelCurrent(uint32_t generation,uint64_t now)const{
  return active&&!stopping&&generation==ticket.generation&&modelHostNs&&now>=modelHostNs&&
   now-modelHostNs<=uint64_t(kPeerTimeoutUs)*1000&&now<endNs;
 }
 struct WindowSample {
  uint64_t hostNs=0;
  uint32_t gp2=0,uid=0,model=0,delayUs=0,phase=0,timingGapUs=0;
  uint32_t leadUs=0,timingReason=0,windowPeer=0,syncGp2=0,delayAtPeerUs=0,awSequence=0,downTu=0,channel6Slots=0,channel149Slots=0,streak=0;
  uint32_t queueDepth=0,queueOffset=0;
  uint64_t offeredNs=0;
  bool readyPeer=false,localOpen=false;
  uint8_t destination[6]={};
 };
 WindowSample requestWindow,startedWindow;
 // Only the gated native worker claims TX. Keep its original Ethernet packet
 // alive across a blocking completion/retry without pinning a kernel stack frame.
 NativeDiscoverySession::Packet claimedTx;
 static constexpr uint32_t NoVisit=UINT32_MAX;
 bool peerReady(const NativeDiscoverySession &d,const uint8_t *target)const{
  if(target[0]&1)return true;
  const int index=d.peerIndex(target);
  return index>=0&&d.peers[index].published&&d.peers[index].prepared&&
   d.peers[index].key.generation==ticket.generation&&d.peers[index].key.epoch==modelEpoch;
 }
 // The shared port accepts one link-local IPv6 address pair per unicast MAC pair.
 // Extension headers and other protocols retain their place in the peer FIFO.
 static uint32_t tcpFlow(const uint8_t *b,size_t length){
  if(length<74 || b[20]!=6 || dataBe16(b+12)!=0x86dd || (b[14]>>4)!=6)return 0;
  const unsigned header=(b[66]>>4)*4;
  if(header<20 || header>length-54 || dataBe16(b+18)!=length-54)return 0;
  return (uint32_t(dataBe16(b+54))<<16)|dataBe16(b+56);
 }
 static uint32_t tcpFlow(const NativeDiscoverySession::Packet &packet){return tcpFlow(packet.bytes,packet.length);}
 static bool outgoingOpen(const NativeDiscoverySession::Packet &packet){
  if(packet.length<74 || packet.bytes[20]!=6 || (packet.bytes[67]&0x3f)!=2 ||
     (packet.bytes[0]&1) || (packet.bytes[66]>>4)*4u!=packet.length-54)return false;
  const auto ports=tcpFlow(packet);
  const auto remote=uint16_t(ports);
  return (ports>>16)>=49152 && (remote==8770 || remote>=49152);
 }
 void noteSubmittedSyn(const NativeDiscoverySession &d,const NativeDiscoverySession::Packet &packet,uint64_t now){
  if(!systemManaged || !d.sharedBsd || !outgoingOpen(packet))return;
  const auto *eth=packet.bytes;
  const int index=d.peerIndex(eth);
  if(index<0 || d.peers[index].retiring)return;
  auto &header=synHeaders[synSubmitted++%SynHistory];
  header={};
  header.submittedNs=now;header.channel=radioChannel;
  header.length=uint8_t(packet.length-54); // outgoingOpen checked the TCP data offset and absence of payload.
  memcpy(header.peer,eth,6);
  memcpy(header.tcp,eth+54,header.length);
  auto &wait=synWait[index];
  const auto ports=quicPorts(eth,false);
  // A background 8770 discovery must not displace a live high-port connection.
  if(wait.current(modelEpoch,now) && !memcmp(wait.peer,eth,6) && uint16_t(wait.ports)!=8770 && uint16_t(ports)==8770)return;
  wait.connected=false;wait.sent=now;wait.model=modelEpoch;wait.channel=radioChannel;wait.ports=ports;
  wait.expectedAck=((uint32_t(dataBe16(eth+58))<<16)|dataBe16(eth+60))+1u;
  memcpy(wait.peer,eth,6);++synWaitStarts;
 }
 // A newly opened receiver needs to return SYN-ACK and TLS before bulk evidence exists.
 static bool serviceReply(const NativeDiscoverySession &d,const NativeDiscoverySession::Packet &p,uint64_t now){
  if(!d.sharedBsd || !d.open || d.closed || p.length<74 || dataBe16(p.bytes+54)!=8770 ||
     (p.bytes[67]&0x14)!=0x10 || (tcpFlow(p)>>16)!=8770)return false;
  const int i=d.peerIndex(p.bytes);if(i<0)return false;
  const auto &peer=d.peers[i];
  return peer.published && !peer.retiring && peer.incomingSynAt && p.at>=peer.incomingSynAt &&
   now>=p.at && now-peer.incomingSynAt<d.TransferFlowLifetimeNs &&
   peer.incomingPort && peer.incomingPort==dataBe16(p.bytes+56);
 }
 static bool airDropTcp(uint32_t flow){return (flow>>16)==8770 || (flow&65535)==8770;}
 static uint8_t airDropTcpHeaderFlags(const NativeDiscoverySession::Packet &packet){
  if(!airDropTcp(tcpFlow(packet)) || (packet.bytes[0]&1) ||
     (packet.bytes[66]>>4)*4u!=packet.length-54)return 0;
  return packet.bytes[67]&0x3f;
 }
 static bool airDropTcpHandshake(const NativeDiscoverySession::Packet &packet){
  const auto flags=airDropTcpHeaderFlags(packet);
  return flags==2 || flags==0x12;
 }
 // Track portable QUIC header fields. Cryptographic and service validation stay in sharingd.
 static unsigned quicPayload(const uint8_t *eth,size_t length){
  if(length<14+40+8+17 || (eth[0]&1) || eth[20]!=17 ||
     dataBe16(eth+12)!=0x86dd || !dataIpv6(eth+14,length-14) ||
     eth[22]==0xff || eth[38]==0xff || !(eth[62]&0x40))return 0;
  const auto udp=eth+54;
  const auto size=dataBe16(udp+4),source=dataBe16(udp),destination=dataBe16(udp+2);
  if(size!=length-54 || !source || !destination || source==5353 || destination==5353 || !dataBe16(udp+6))return 0;
  return size-8;
 }
 static uint32_t quicPorts(const uint8_t *eth,bool receive){
  return (uint32_t(dataBe16(eth+(receive?56:54)))<<16)|dataBe16(eth+(receive?54:56));
 }
 bool flowCurrent(const TransferFlow &flow,uint64_t now)const{
  return flow.at && now>=flow.at && now-flow.at<RetargetIntervalNs;
 }
 bool wideTransferReady(uint64_t now)const{
  const auto &flow=transferFlows[transferFlowIndex];
  return flowCurrent(flow,now) && flow.bytes>=BulkTransferBytes && !memcmp(flow.peer,transferPeer,6) && flow.wideReady();
 }
 bool returningToDiscovery(unsigned channel)const{
  return channel==6 || (preferWideDiscovery && channel==149 && radioChannel!=6);
 }
 bool quicTx(const NativeDiscoverySession::Packet &packet,uint64_t now)const{
  const auto *eth=packet.bytes;
  const auto length=quicPayload(eth,packet.length);
  if(!length)return false;
  if(quicInitial(eth+62,length))return true;
  return knownQuicFlow(eth,now);
 }
 // TCP sequence tracking uses wire port order separately for each data direction.
 bool tcpTransferTx(const uint8_t *eth,size_t length,uint64_t now)const{
  const auto &flow=transferFlows[transferFlowIndex];
  const auto ports=tcpFlow(eth,length);
  if(!airDropTcp(ports) || flow.quic || flow.bytes<BulkTransferBytes || !flowCurrent(flow,now) ||
     memcmp(eth,transferPeer,6) || memcmp(eth,flow.peer,6))return false;
  const unsigned header=(eth[66]>>4)*4u;
  if(flow.tcpInbound)return !(eth[0]&1) && (eth[67]&0x3f)==0x10 && header==length-54 &&
   quicPorts(eth,true)==flow.ports;
  return ports==flow.ports && !(eth[67]&0x07) && header<length-54;
 }
 bool tcpTransferTx(const NativeDiscoverySession::Packet &p,uint64_t now)const{
  return tcpTransferTx(p.bytes,p.length,now);
 }
 bool confirmedTcpUpload(const uint8_t *eth,size_t length,uint64_t now)const{
  const auto &flow=transferFlows[transferFlowIndex];
  return !flow.tcpInbound && uint16_t(flow.ports)==8770 && flow.uploadAckBytes>=BulkTransferBytes &&
   transferRecent(now) && tcpTransferTx(eth,length,now);
 }
 bool bulkTxPacket(const NativeDiscoverySession::Packet &p,uint64_t now)const{
  if(p.basicRetry() || p.length<74)return false;
  if(p.bytes[20]==6)return tcpTransferTx(p,now) && p.length-54-(p.bytes[66]>>4)*4u>=1024;
  return quicPayload(p.bytes,p.length)>=1024 && !(p.bytes[62]&0x80) && quicTx(p,now);
 }
 // TCP can split an established transfer into small data segments for
 // seconds. Never use them to prove a file, negotiate BA or promote ACKs.
 bool aggregateTxPacket(const NativeDiscoverySession::Packet &p,uint64_t now)const{
  if(bulkTxPacket(p,now))return true;
  if(p.basicRetry() || p.length<=74 || p.bytes[20]!=6 || (p.bytes[67]&0x37)!=0x10 ||
     dataBe16(p.bytes+56)!=8770 || !bulkWindowPeer(p.bytes,now))return false;
  return confirmedTcpUpload(p.bytes,p.length,now);
 }
 bool uploadWindowPacket(const NativeDiscoverySession::Packet &p,uint64_t now)const{
  // A retry keeps its peer window. bulkTxPacket independently excludes basic-rate retries.
  if(p.length>=74 && p.bytes[20]==6)
   return confirmedTcpUpload(p.bytes,p.length,now);
  // A short datagram at the head of a confirmed upload precedes later full-size data.
  return confirmedUpload(p.bytes,p.length,now,1) &&
   (p.length+26>=1024 || (p.length>=74 && bulkWindowPeer(p.bytes,now)));
 }
 bool shortBulkUnicast(const NativeDiscoverySession::Packet &p,uint64_t now)const{
  if(p.length<74 || p.length+26>=1024 || p.softwareRetries || !bulkWindowPeer(p.bytes,now))return false;
  return airDropTcpHeaderFlags(p)==0x10 || confirmedTcpUpload(p.bytes,p.length,now) ||
         (!(p.bytes[62]&0x80) && quicTx(p,now));
 }
 bool confirmedUpload(const uint8_t *eth,size_t length,uint64_t now,unsigned minimumPayload=1024)const{
  const auto &flow=transferFlows[transferFlowIndex];
  const auto payload=quicPayload(eth,length);
  return payload && payload>=minimumPayload && !(eth[62]&0x80) && transferRecent(now) &&
   !memcmp(eth,transferPeer,6) && flow.quic && flowCurrent(flow,now) && flow.uploadAckBytes>=BulkTransferBytes &&
   flow.ports==quicPorts(eth,false) && !memcmp(flow.peer,eth,6);
 }
 bool queuedUploadPair(const NativeDiscoverySession &d,uint64_t now,bool stalledFlow=false,bool firstProbe=false,unsigned selected=0)const{
  if(d.txCount<2 || selected>d.txCount-2u)return false;
  const auto &flow=transferFlows[transferFlowIndex];
  // Rate setup needs a pair at the selected queue position. Channel comparison needs backlog for this flow anywhere in the shared FIFO.
  unsigned matched=0,bytes=0;bool needFullBacklog=false;
  for(unsigned i=selected;i<(stalledFlow?d.txCount:selected+2);++i){
   const auto &p=d.tx[(d.txHead+i)%d.QueueCapacity];
   if(p.length<1024 || memcmp(p.bytes,flow.peer,6) || !bulkTxPacket(p,now) ||
      (flow.quic && (p.bytes[20]!=17 || quicPorts(p.bytes,false)!=flow.ports)) ||
      (!flow.quic && p.bytes[20]!=6) || !d.queuedPacketCurrent(p,now))continue;
   if(stalledFlow && !matched && now-p.at<UploadFeedback::CycleNs){
    // A full matching backlog can keep moving without one packet waiting a whole cycle.
    if(!firstProbe || now-p.at<uint64_t(NativeSyncProfile::periodUs)*1000)return false;
    needFullBacklog=true;
   }
   bytes+=p.length;
   if(++matched>=2 && (!needFullBacklog || bytes>=BulkTransferBytes))return true;
  }
  return false;
 }
 bool receiveFeedback(const NativeDiscoverySession::Packet &packet,uint64_t now,bool allowRetry=false)const{
  const auto &flow=transferFlows[transferFlowIndex];
  constexpr uint64_t cycleNs=uint64_t(NativeSyncProfile::periodUs)*kChannelSequenceSlots*1000;
  if((packet.softwareRetries && !allowRetry) || packet.length+26>=1024 || flow.bulkRxChannel!=radioChannel ||
     !flow.lastBulkRxNs || now<flow.lastBulkRxNs || now-flow.lastBulkRxNs>=cycleNs)return false;
  if(!flow.quic)return bulkWindowPeer(packet.bytes,now) && flow.tcpInbound && tcpTransferTx(packet,now);
  return quicPayload(packet.bytes,packet.length) && !(packet.bytes[62]&0x80) && bulkWindowPeer(packet.bytes,now) && flowCurrent(flow,now) &&
   !memcmp(flow.peer,packet.bytes,6) && flow.ports==quicPorts(packet.bytes,false);
 }
 unsigned tcpCreditWaitUs(const uint8_t *peerMac,uint64_t now){
  constexpr unsigned visit=ItlP2p::ListenerTimeEvent::DurationTu*1024;
  const unsigned predicted=uploadCreditWaitUs(peerMac,now,true);
  // A distant opening used to reduce the budget to one visit just
  // when the last spill entry filled. Saturate at the existing hard cap.
  return predicted<=2*visit?predicted:2*visit;
 }
 unsigned uploadCreditWaitUs(const uint8_t *peerMac,uint64_t now,bool firstOnly=false){
  constexpr unsigned visitUs=ItlP2p::ListenerTimeEvent::DurationTu*1024;
  if(!epochHostNs || now<epochHostNs || !modelCurrent(ticket.generation,now))return visitUs;
  const auto gp2=epochGp2+uint32_t((now-epochHostNs)/1000);
  const auto *peer=peerTableFind(peers,peerMac);
  SharedFollowerWindow window;
  if(!peer || !compatibleWindow(*peer,gp2,radioChannel,window))return visitUs;
  // START may already have passed in the current slot. Allow the next advertised visit to drain a credit.
  constexpr unsigned period=NativeSyncProfile::periodUs;
  const auto phase=gp2-window.boundary;
  const unsigned slot=window.aw/NativeSyncProfile::presence;
  unsigned firstOpening=0;
  for(unsigned i=1;i<=kChannelSequenceSlots;++i){
   if(!(window.slots & (1u<<((slot+i)%kChannelSequenceSlots))))continue;
   const unsigned opening=i*period-phase;
   if(firstOnly || firstOpening)return opening+visitUs;
   firstOpening=opening;
  }
  // A refused first grant can be followed by another opening in this sequence.
  return firstOpening?firstOpening+visitUs:visitUs;
 }
 bool knownQuicFlow(const uint8_t *eth,uint64_t now,bool requireReply=false)const{
  const auto ports=quicPorts(eth,false);
  for(const auto &flow:transferFlows)
   if(flow.quic && !flow.quicReopening && flowCurrent(flow,now) && flow.ports==ports &&
      !memcmp(flow.peer,eth,6) && (!requireReply || (flow.quicReplyNs && now>=flow.quicReplyNs &&
      now-flow.quicReplyNs<RetargetIntervalNs)))return true;
  return false;
 }
 bool quicOpeningPacket(const uint8_t *eth,unsigned payload,uint64_t now)const{
  return quicInitial(eth+62,payload) ||
   (quicHandshake(eth+62,payload) && knownQuicFlow(eth,now,true));
 }
 // Sparse schedules can leave most of the cycle unavailable on the current primary.
 // Bound retention from the original offer even if the packet is retried.
 bool sparseQuicOffer(const uint8_t *eth,size_t length,uint64_t now){
  if(!systemManaged || !epochHostNs || now<epochHostNs ||
     !modelCurrent(ticket.generation,now))return false;
  const auto payload=quicPayload(eth,length);
  if(!payload)return false;
  const auto *peer=peerTableFind(peers,eth);
  const auto gp2=epochGp2+uint32_t((now-epochHostNs)/1000);
  SharedFollowerWindow window;
  if(!peer || gp2-peer->lastSeenGp2>kPeerTimeoutUs || !window.resolvePeer(*peer,gp2,radioChannel))return false;
  if(unsigned(__builtin_popcount(window.slots))>PeerMulticastWindow::IdleMaxEntries)return false;
  // Initial packets precede tuple registration. Handshake packets require a peer reply.
  return (eth[62]&0x80)?quicOpeningPacket(eth,payload,now):knownQuicFlow(eth,now);
 }
 bool discoveryHandshake(const NativeDiscoverySession::Packet &packet,uint64_t now)const{
  return airDropTcpHandshake(packet) || (packet.length>62 && (packet.bytes[62]&0x80) && quicTx(packet,now));
 }
 const uint8_t *otherPeerQuicOpening(const NativeDiscoverySession &d,const uint8_t *owner,uint64_t now)const{
  const TransferFlow *latest=nullptr;
  for(const auto &flow:transferFlows){
   const auto offered=flow.quicInitialOfferedNs;
   if(!offered || now<offered || now-offered>=UploadFeedback::CycleNs ||
      (latest && offered<=latest->quicInitialOfferedNs) ||
      !memcmp(flow.peer,owner,6) || !peerReady(d,flow.peer))continue;
   latest=&flow;
  }
  return latest?latest->peer:nullptr;
 }
 bool otherPeerHandshakePending(const NativeDiscoverySession &d,uint64_t now)const{
  // Yield one complete rendezvous sequence per SYN retry. Keep the longer history for station handoff.
  if(d.otherPeerAwaitingSynAck(transferPeer,now,UploadFeedback::CycleNs))return true;
  for(unsigned i=0;i<d.txCount;++i){
   const auto &p=d.tx[(d.txHead+i)%d.QueueCapacity];
   if(!(p.bytes[0]&1) && memcmp(p.bytes,transferPeer,6) && discoveryHandshake(p,now) &&
      peerReady(d,p.bytes) && d.queuedPacketCurrent(p,now))return true;
  }
  return false;
 }
 bool firstUploadMustYield(const NativeDiscoverySession &d,uint64_t now)const{
  // An active local AirDrop receiver can be on a different tuple or peer.
  return (receiveServiceAtNs && now>=receiveServiceAtNs && now-receiveServiceAtNs<UploadFeedback::CycleNs) ||
         otherPeerHandshakePending(d,now);
 }
 bool transferPeerQueued(const NativeDiscoverySession &d,uint64_t now,bool allowReceiveHandoff=false)const{
  if(!transferRecent(now))return false;
  for(unsigned i=0;i<d.txCount;++i){
   const auto &packet=d.tx[(d.txHead+i)%d.QueueCapacity];
   if(memcmp(packet.bytes,transferPeer,6) || !d.queuedPacketCurrent(packet,now))continue;
   if(allowReceiveHandoff){
    // Discovery, close and pure TCP ACKs still drain. Only file data on
    // the active tuple should keep an idle station from yielding to a receiver.
    const auto &flow=transferFlows[transferFlowIndex];
    if(flow.quic ? confirmedUpload(packet.bytes,packet.length,now,1) :
       !flow.tcpInbound && tcpTransferTx(packet,now))return true;
   }else if(airDropTcp(tcpFlow(packet)) || quicTx(packet,now))return true;
  }
  return false;
 }
 static constexpr uint64_t RetargetIntervalNs=NativeDiscoverySession::TransferFlowLifetimeNs;
 bool transferRecent(uint64_t now)const{
  return transferAtNs && now>=transferAtNs && now-transferAtNs<RetargetIntervalNs;
 }
 bool bulkWindowPeer(const uint8_t *address,uint64_t now)const{
  constexpr uint64_t cycleNs=uint64_t(NativeSyncProfile::periodUs)*kChannelSequenceSlots*1000;
  return transferAtNs && now>=transferAtNs && now-transferAtNs<cycleNs && !memcmp(address,transferPeer,6);
 }
 void clearTransferPath(){
  transferHt={};alternateLastScheduleNs=alternateLastRxNs=0;transferRate={};transferChannelTrial={};
 }
 void forgetPeerFlows(const uint8_t *mac){
  for(auto &wait:synWait)if(!memcmp(wait.peer,mac,6))wait={};
  if(!memcmp(reply.peer,mac,6))reply={};
  for(auto &flow:transferFlows)if(!memcmp(flow.peer,mac,6))flow.reset();
  if(!memcmp(transferPeer,mac,6)){transferAtNs=0;memset(transferPeer,0,sizeof(transferPeer));clearTransferPath();}
 }
 void noteTransferPacket(const uint8_t *eth,size_t length,bool receive,uint64_t now,const RawRxMetadata *metadata=nullptr,uint16_t companionPort=0,
                         const NativeDiscoverySession *registration=nullptr){
  if(!active || !systemManaged || length<74 || (eth[0]&1) ||
     dataBe16(eth+12)!=0x86dd || !dataIpv6(eth+14,length-14))return;
  const auto transport=eth+54;
  const bool quic=eth[20]==17;
  unsigned payload=0;
  uint32_t tail=0;
  bool initial=false;
  if(quic){
   payload=quicPayload(eth,length);
   if(!payload)return;
   initial=quicInitial(eth+62,payload);
  }else{
   if(eth[20]!=6)return;
   const unsigned header=(transport[12]>>4)*4;
   const unsigned segment=dataBe16(eth+18);
   // Discovery on 8770 also uses full-size TCP segments.
   if(header<20 || header>segment)return;
   if(receive && ((transport[13]&0x17)==0x12 || (transport[13]&4))){
    const auto ack=(uint32_t(dataBe16(transport+8))<<16)|dataBe16(transport+10);
    for(auto &wait:synWait){
     if(!wait.current(modelEpoch,now) || wait.ports!=quicPorts(eth,true) || memcmp(wait.peer,eth+6,6))continue;
     if((transport[13]&16) && ack!=wait.expectedAck)continue;
     if(transport[13]&4){wait={};continue;}
     if(!wait.connected)++synWaitReplies;
     if(uint16_t(wait.ports)==8770)wait.connected=true;
     else wait={};
    }
   }
   const auto localPort=dataBe16(transport+(receive?2:0));
   if((transport[13]&7) && localPort==8770){
    for(auto &f:transferFlows)
     if(f.tcpInbound && !f.quic && f.ports==quicPorts(eth,!receive) &&
        !memcmp(f.peer,eth+(receive?6:0),6))f.rxGapAckNs=0;
   }
   if(companionPort && localPort==companionPort && !(transport[13]&0x05) &&
      ((transport[13]&0x02) || header<segment)){
    // Keep the radio available for the registered Companion Link handshake.
    receiveServiceAtNs=now;
   }
   if(dataBe16(transport)!=8770 && dataBe16(transport+2)!=8770)return;
   bool clientHello=false;
   // The short TLS first flight follows the SYN-ACK before the bulk tuple exists.
   if(!receive && segment-header>=6 && segment-header<1024 && dataBe16(transport+2)==8770 &&
      !(transport[13]&7) && transport[header]==22 && transport[header+1]==3 && transport[header+5]==1){
    for(auto &wait:synWait){
     const auto seq=(uint32_t(dataBe16(transport+4))<<16)|dataBe16(transport+6);
     clientHello=wait.connected && wait.current(modelEpoch,now) && wait.ports==quicPorts(eth,false) &&
                 wait.expectedAck==seq && !memcmp(wait.peer,eth,6);
     if(clientHello){wait={};break;}
    }
   }
   reply.observe(eth,receive,segment-header,now,uint8_t(radioChannel),clientHello);
   // Protect local receiver traffic from the ASK reply onward, before bulk classification.
   if(localPort==8770 && !(transport[13]&0x04) && (!receive || header<segment))
       receiveServiceAtNs=now;
   // ACK can be carried by TLS payload. Observe it without consuming the payload.
   {
    auto &out=transferFlows[transferFlowIndex];
    if(receive && preferWideDiscovery && wide80 && radioChannel==149 && (transport[13]&0x37)==0x10 &&
       !out.quic && !out.tcpInbound && flowCurrent(out,now) && transferRecent(now) &&
       !memcmp(out.peer,eth+6,6) && !memcmp(transferPeer,out.peer,6) && out.ports==quicPorts(eth,true)){
     const uint32_t ack=(uint32_t(dataBe16(transport+8))<<16)|dataBe16(transport+10);
     const auto advance=ack-out.peerTcpAck;
     if(advance && advance<0x80000000u && out.tail-ack<0x80000000u){
      out.peerTcpAck=ack;out.homeUploadReturnNs=now;
      if(header<segment)++tcpPayloadProgress;
     }
    }
    if(header==segment)return;
   }
   payload=segment-header;
   tail=((uint32_t(dataBe16(transport+4))<<16)|dataBe16(transport+6))+payload;
  }
  const auto mac=eth+(receive?6:0);
  const bool otherActive=transferRecent(now) && memcmp(transferPeer,mac,6);
  const uint32_t ports=quicPorts(eth,quic&&receive);
  const auto publishedRadioRx=[&]{
   return receive && metadata && registration && registration->open && !registration->closed &&
      registration->sharedBsd && registration->epoch==epoch && registration->generation==ticket.generation &&
      peerReady(*registration,mac);
  };
  // A confirmed inbound TCP open may take over after the previous peer's
  // bulk window has gone idle, even though its tuple is still cached.
  const bool receiveHandoff=otherActive && !quic && receive && payload>=1024 &&
      dataBe16(transport+2)==8770 && dataBe16(transport) && publishedRadioRx() &&
      registration->incomingOpen(mac,now,dataBe16(transport)) &&
      !bulkWindowPeer(transferPeer,now) && !transferPeerQueued(*registration,now,true);
  if(otherActive && !quic && !receiveHandoff)return;
  // TCP discovery also sends MTU-sized TLS records. Losing a QUIC Initial
  // is irreversible for subsequent short headers, unlike a TCP high-water mark.
  // Rank only replaceable slots. Never reuse proof across tuples or epochs.
  const auto priority=[&](const TransferFlow &f)->unsigned{
   if(!flowCurrent(f,now))return 0;
   if(f.quic && f.quicLocalSeen && f.quicReplyNs && now>=f.quicReplyNs &&
      now-f.quicReplyNs<RetargetIntervalNs)return 3;
   if(f.quic || f.bytes>=BulkTransferBytes)return 2;
   return 1;
  };
  TransferFlow *flow=nullptr,*priorTuple=nullptr;
  unsigned lowest=~0u;
  bool match=false,reopening=false;
  for(auto &candidate:transferFlows){
   const bool same=candidate.quic==quic && (quic || candidate.tcpInbound==receive) &&
      candidate.ports==ports && !memcmp(candidate.peer,mac,6);
   if(same && flowCurrent(candidate,now)){flow=&candidate;match=true;break;}
   if(same && quic && candidate.at && now>=candidate.at)priorTuple=&candidate;
   // A new handshake to the same device can arrive between two bursts of a file.
   if(&candidate==&transferFlows[transferFlowIndex] && transferRecent(now))continue;
   if(otherActive && flowCurrent(candidate,now) && !memcmp(candidate.peer,transferPeer,6))continue;
   if(candidate.at>now)continue;
   const unsigned rank=priority(candidate);
   if(!flow || rank<lowest || (rank==lowest && candidate.at<flow->at)){
    lowest=rank;flow=&candidate;
   }
  }
  if(!match && priorTuple && !transferRecent(now)){
   // An Initial replaces old proof even if an unused slot is available.
   flow=priorTuple;
   // QUIC keeps short headers across an idle interval. Reopen only the earlier
   // file tuple after fresh radio RX from the still-published BSD neighbor.
   const bool priorFile=flow->quicLocalSeen && flow->quicReplyNs && flow->bytes>=BulkTransferBytes &&
       (flow->uploadAckBytes>=BulkTransferBytes || flow->wideRxBytes>=BulkTransferBytes);
   reopening=flow==&transferFlows[transferFlowIndex] && (priorFile || flow->quicReopening) &&
       !(eth[62]&0x80) && !memcmp(transferPeer,mac,6) && publishedRadioRx();
  }
  if(!flow)return;
  // A retransmission or gap fill is fresh RX evidence even below the TCP high-water mark.
  if(!quic && match && flow==&transferFlows[transferFlowIndex] && flow->bytes>=BulkTransferBytes && transferRecent(now)){
   flow->at=transferAtNs=now;
   if(receive){
    if(payload>=1024 && flow->rxVht80Two && flow->rxAmpdu)flow->noteReceiveGap(radioChannel,now);
    flow->lastBulkRxNs=now;flow->bulkRxChannel=radioChannel;
    if(radioChannel!=6)alternateLastRxNs=now;
   }
  }
  if(!quic && payload<1024){
   // An established upload may finish with a short segment. Otherwise
   // its final cumulative ACK is beyond tail and looks like a stalled BA.
   // Never let small writes qualify, refresh or take over a file flow.
   if(payload && match && !receive && flow==&transferFlows[transferFlowIndex] &&
      flow->uploadAckBytes>=BulkTransferBytes && transferRecent(now) &&
      !memcmp(mac,transferPeer,6) && (transport[13]&0x37)==0x10 &&
      tail-flow->tail<0x80000000u)flow->tail=tail;
   return;
  }
  if(!match){
   if(quic && !reopening && !initial){
    if(!receive && payload>=1024 && !(eth[62]&0x80))++unknownShortTx;
    return;
   }
   if(flow->quic && flowCurrent(*flow,now))++evictedQuic;
   if(!quic)for(const auto &f:transferFlows)
    if(f.quic && f.at<flow->at && priority(f)>lowest){++retainedQuic;break;}
   flow->reset();flow->quic=quic;flow->tcpInbound=!quic && receive;flow->at=now;flow->ports=ports;flow->tail=tail;flow->bytes=quic?0:payload;
   flow->quicLocalSeen=quic && !receive;
   if(initial && !receive)flow->quicInitialOfferedNs=now;
   if(reopening){flow->quicReopening=true;transferAtNs=0;clearTransferPath();}
   if(flow->tcpInbound)flow->ackedTcpTail=tail-payload;
   else if(!quic)flow->peerTcpAck=tail-payload;
   memcpy(flow->peer,mac,6);return;
  }
  // Either endpoint can send the Initial. Only a subsequent peer datagram on
  // this tuple can establish or refresh proof after a local packet was queued.
  if(quic){
   if(flow->quicReopening && receive && !publishedRadioRx())return;
   if(!receive){
    flow->quicLocalSeen=true;
    if(initial)flow->quicInitialOfferedNs=now;
   }else if(flow->quicLocalSeen){flow->quicReplyNs=now;flow->quicReopening=false;}
   // A short-header datagram lets the established connection leave discovery policy.
   if(!(eth[62]&0x80))flow->quicInitialOfferedNs=0;
   // Wait for a new local send and its peer return before counting file bytes.
   if(flow->quicReopening)return;
  }
  // Keep the new QUIC tuple through the previous peer's activity timeout.
  if(otherActive && !receiveHandoff){flow->at=now;return;}
  uint32_t advance=payload;
  if(quic){
   flow->at=now;
   if(eth[62]&0x80)return;
   if(receive && preferWideDiscovery && radioChannel==149 && wide80){
    if(payload>=1024)flow->downloadFeedback.observeFeedback(true,payload,now);
    if(payload>=1024 && flow->wideRxBytes<BulkTransferBytes){
     flow->wideRxBytes+=payload;
     // A download must build its own baseline even if this tuple previously uploaded.
     if(flow->wideRxBytes>=BulkTransferBytes)flow->comparison.reset();
    }
    else if(payload<1024 && flow->wideFirstAckNs && now>=flow->wideFirstAckNs){
     flow->homeUploadReturnNs=now;
     flow->wideFeedback.observeFeedback(false,payload,now-flow->wideFirstAckNs);
    }
   }
   if(payload<1024){
    if(receive && transferRecent(now)){
     auto &trial=transferChannelTrial;
     if(radioChannel!=6 && trial.outbound && trial.quic && trial.ports==ports &&
        trial.alternate==radioChannel && (trial.phase==TransferChannelTrial::Measuring ||
                                          trial.phase==TransferChannelTrial::KeepAlternate))
      alternateLastRxNs=now;
     trial.uploadActivity(radioChannel,ports,false,payload,now);
    }
    return;
   }
  }else{
   advance=tail-flow->tail;
   if(!advance || advance>=0x80000000u)return;
   flow->tail=tail;flow->at=now;
  }
  // 16 KiB clears the discovery exchanges observed on this transport.
  if(flow->bytes<BulkTransferBytes)flow->bytes+=advance<payload?advance:payload;
  if(flow->bytes<BulkTransferBytes)return;
  if(receiveHandoff){
   discoveryReturnNs=0;alternateUploadAckNs=0;
  }
  if(receiveHandoff || !transferRecent(now))clearTransferPath();
  transferFlowIndex=unsigned(flow-transferFlows);memcpy(transferPeer,mac,6);transferAtNs=now;
  // The caller has accepted this packet from the current firmware RX residency.
  if(receive){
   if(quic){
    receiveServiceAtNs=now;
    if(flow->wideRxBytes>=BulkTransferBytes && metadata && metadata->ampdu)
     flow->noteReceiveGap(radioChannel,now);
   }
   if(!quic && preferWideDiscovery && radioChannel==149 && wide80){
    const auto fresh=advance<payload?advance:payload;
    flow->downloadFeedback.observeFeedback(true,fresh,now);
    if(flow->wideRxBytes<BulkTransferBytes)flow->wideRxBytes+=fresh;
   }
   flow->lastBulkRxNs=now;flow->bulkRxChannel=radioChannel;
   if(metadata && metadata->rateValid){
    flow->rxLastRate=metadata->rateFlags;
    if(metadata->rateFlags&(1u<<26)){
     ++flow->rxVht;
     if(((metadata->rateFlags>>11)&3u)==2){
      ++flow->rxVht80;
      if(((metadata->rateFlags>>4)&3u)==1)++flow->rxVht80Two;
     }
    }
    else if(metadata->rateFlags&(1u<<8)){
     ++flow->rxHt;
     if(((metadata->rateFlags>>11)&3u)==1)++flow->rxHt40;
    }else ++flow->rxOtherRate;
    if(metadata->ampdu)++flow->rxAmpdu;
   }
   if(preferWideDiscovery && flow->wideRxBytes>=BulkTransferBytes)
    flow->comparison.advance(radioChannel,now,advance<payload?advance:payload);
   if(radioChannel!=6)alternateLastRxNs=now;
   transferChannelTrial.sample(radioChannel,ports,quic,false,advance<payload?advance:payload,now);
  }
 }
 void measureUploadCompletion(TransferFlow &flow,uint64_t now,unsigned bytes){
  flow.comparison.advance(radioChannel,now,bytes);
  if(bytes && &flow==&transferFlows[transferFlowIndex] && flow.comparison.roundTrip &&
     radioChannel==flow.comparison.trialChannel)alternateUploadAckNs=now;
 }
 // The ten-second tuple cache outlives an idle receive station. Only
 // firmware-confirmed file traffic with a live reverse path can take it over.
 bool handoffIdleTcpReceiver(const NativeDiscoverySession &d,const NativeDiscoverySession::Packet &packet,uint64_t now){
  const auto &old=transferFlows[transferFlowIndex];
  constexpr auto quiet=2*UploadFeedback::CycleNs;
  const auto *eth=packet.bytes;
  if(!old.tcpInbound || old.quic || uint16_t(old.ports)!=8770 || memcmp(old.peer,transferPeer,6) ||
     now<transferAtNs || now-transferAtNs<quiet ||
     (receiveServiceAtNs && (now<receiveServiceAtNs || now-receiveServiceAtNs<quiet)) ||
     !d.open || d.closed || !d.sharedBsd || d.epoch!=epoch || d.generation!=ticket.generation ||
     !peerReady(d,eth))return false;
  const auto payload=quicPayload(eth,packet.length);
  if(payload<1024 || (eth[62]&0x80))return false;
  for(auto &next:transferFlows){
   if(!next.quic || next.quicReopening || !next.quicLocalSeen || !flowCurrent(next,now) ||
      next.ports!=quicPorts(eth,false) || memcmp(next.peer,eth,6) ||
      next.quicReplyNs<=transferAtNs || next.quicReplyNs>now || now-next.quicReplyNs>=quiet ||
      next.uploadAckBytes || next.wideRxBytes || next.bytes>=BulkTransferBytes)continue;
   next.bytes+=payload;
   if(next.bytes<BulkTransferBytes)return false;
   clearTransferPath();discoveryReturnNs=alternateUploadAckNs=0;
   transferFlowIndex=unsigned(&next-transferFlows);memcpy(transferPeer,eth,6);transferAtNs=now;
   next.uploadAckBytes=next.bytes-payload;
   return true;
  }
  return false;
 }
 void noteUploadAck(const NativeDiscoverySession::Packet &packet,uint64_t now,const NativeDiscoverySession *registration=nullptr){
  if(!transferRecent(now))return;
  if(memcmp(packet.bytes,transferPeer,6) && (!registration || !handoffIdleTcpReceiver(*registration,packet,now)))return;
  if(packet.length>=74 && packet.bytes[20]==6){
   auto &flow=transferFlows[transferFlowIndex];
   if(flow.tcpInbound){
    if(!preferWideDiscovery || !tcpTransferTx(packet,now))return;
    const uint32_t ack=(uint32_t(dataBe16(packet.bytes+62))<<16)|dataBe16(packet.bytes+64);
    const uint32_t advance=ack-flow.ackedTcpTail;
    if(advance<0x80000000u && flow.tail-ack<0x80000000u){
     flow.ackedTcpTail=ack;
     flow.rxGapAckNs=ack!=flow.tail && flow.bulkRxChannel==radioChannel ? now:0;
     if(advance && radioChannel==149 && wide80)
      flow.downloadFeedback.observeFeedback(false,uint32_t(packet.length),now);
    }
    return;
   }
   if(!aggregateTxPacket(packet,now))return;
   const unsigned bytes=unsigned(packet.length)-54-(packet.bytes[66]>>4)*4u;
   // Link-layer success can repeat an already acknowledged TCP range.
   const uint32_t end=((uint32_t(dataBe16(packet.bytes+58))<<16)|dataBe16(packet.bytes+60))+bytes;
   const uint32_t advance=flow.uploadAckBytes?end-flow.ackedTcpTail:bytes;
   if(!advance || advance>=0x80000000u)return;
   flow.ackedTcpTail=end;
   uploadServiceAtNs=now;
   const unsigned fresh=advance<bytes?advance:bytes;
   if(preferWideDiscovery && radioChannel==149 && wide80){
    // Keep the 16 KiB channel scoring threshold separate from the most
    // recent forward progress. A short final burst still needs its ACK.
    flow.noteHomeUpload(fresh,now);flow.txFeedbackNs=now;
   }
   if(flow.uploadAckBytes<BulkTransferBytes)flow.uploadAckBytes+=fresh;
   if(preferWideDiscovery && (radioChannel!=149 || wide80))measureUploadCompletion(flow,now,fresh);
   transferChannelTrial.sample(radioChannel,flow.ports,false,true,fresh,now);
   return;
  }
  const auto payload=quicPayload(packet.bytes,packet.length);
  if(!payload || (packet.bytes[62]&0x80))return;
  const auto ports=quicPorts(packet.bytes,false);
  for(auto &flow:transferFlows){
   if(!flow.quic || flow.quicReopening || !flowCurrent(flow,now) || flow.ports!=ports || memcmp(flow.peer,packet.bytes,6))continue;
   if(payload<1024){
    if(preferWideDiscovery && radioChannel==149 && wide80)flow.downloadFeedback.observeFeedback(false,payload,now);
    return;
   }
   // Qualify across cycles on this live flow; measure rates over one cycle per channel.
   if(preferWideDiscovery && radioChannel==149 && wide80){
    flow.noteHomeUpload(payload,now);
    if(!flow.wideFirstAckNs)flow.wideFirstAckNs=now;
    if(now>=flow.wideFirstAckNs)flow.wideFeedback.observeFeedback(true,payload,now-flow.wideFirstAckNs);
   }
   if(preferWideDiscovery && flow.wideRxBytes<BulkTransferBytes && (radioChannel!=149 || (wide80 && (flow.wideFeedback.earlyUpload || flow.comparison.start))))
    measureUploadCompletion(flow,now,payload);
   if(flow.uploadAckBytes<BulkTransferBytes)flow.uploadAckBytes+=payload;
   if(flow.uploadAckBytes>=BulkTransferBytes){
    uploadServiceAtNs=now;
    transferChannelTrial.sample(radioChannel,ports,true,true,payload,now);
   }
   return;
  }
 }
 // Choose from the advertised peer visits before consulting the PHY.
 unsigned selectPeerChannel(const NativeDiscoverySession &d,uint32_t gp2,uint64_t now,
                            const uint8_t *target=nullptr,bool preferAlternate=false,const NativeChannelMask *allowed=nullptr,unsigned fallback=6,bool keepCurrent=false,bool compareWorking=false)const{
  if(!systemManaged || !d.sharedBsd || !d.open || d.epoch!=epoch || !modelCurrent(ticket.generation,now))return fallback;
  unsigned selected=0;
  for(unsigned i=0;i<peers.count;++i){
   const auto &peer=peers.peers[i];
   if((target && memcmp(target,peer.address,6)) ||
      !peer.diagnosticId || uint32_t(gp2-peer.lastSeenGp2)>kPeerTimeoutUs ||
      !peerReady(d,peer.address))continue;
   if(!scheduleConsistentWithSync(peer.sync,peer.channels))return fallback;
   unsigned faster=6,best=0,slots6=0,workingVisits=0;
   SharedFollowerWindow window;
   for(unsigned j=0;j<peer.channels.count;++j){
    const auto channel=peer.channels.entries[j].channel;
    if(channel==6){
     if(peer.channels.encoding!=3 || peerPrimaryCompatible(6,peer.channels.entries[j].auxiliary))++slots6;
     continue;
    }
    if(!nativeOperatingClass(channel) || (allowed && !allowed->has(channel)))continue;
    unsigned visits=0;
    for(unsigned k=0;k<peer.channels.count;++k){
     const auto &entry=peer.channels.entries[k];
     if(entry.channel!=channel)continue;
     if(peer.channels.encoding!=3 || peerPrimaryCompatible(channel,entry.auxiliary))++visits;
    }
    if(!visits)continue;
    if((preferAlternate || keepCurrent) && radioChannel==channel && window.resolvePeer(peer,gp2,channel)){
     if(!compareWorking)return channel;
     workingVisits=visits;
    }
    if(visits>best || (visits==best && channel<faster)){best=visits;faster=channel;}
   }
   if(workingVisits && (best<=workingVisits || best<=slots6))return radioChannel;
   if(!best || (!preferAlternate && best<=slots6)){
    if(slots6 && (!allowed || allowed->has(6)) && window.resolvePeer(peer,gp2,6))return 6;
    return fallback;
   }
   if(!window.resolvePeer(peer,gp2,faster) ||
      (selected && selected!=faster))return fallback;
   selected=faster;
  }
  return selected?selected:fallback;
 }
 static uint16_t compatibleSlotMask(const ChannelSequence &channels,unsigned channel){
  uint16_t slots=0xffff;
  if(channels.encoding==3)for(unsigned i=0;i<channels.count;++i){
   const auto &entry=channels.entries[i];
   if(entry.channel==channel && !peerPrimaryCompatible(channel,entry.auxiliary))slots&=~(1u<<i);
  }
  return slots;
 }
 static bool compatibleWindow(const Peer &peer,uint32_t gp2,uint8_t channel,SharedFollowerWindow &window){
  if(!window.resolvePeer(peer,gp2,channel))return false;
  window.slots&=compatibleSlotMask(peer.channels,channel);
  return window.slots!=0;
 }
 bool otherDiscoveryPeer(const NativeDiscoverySession &d,uint32_t gp2,uint64_t now)const{
  if(!modelCurrent(ticket.generation,now))return false;
  for(unsigned i=0;i<peers.count;++i){
   const auto &peer=peers.peers[i];
   if(!memcmp(peer.address,transferPeer,6) || gp2-peer.lastSeenGp2>kPeerTimeoutUs || !peerReady(d,peer.address))continue;
   SharedFollowerWindow window;
   if(compatibleWindow(peer,gp2,149,window) && window.overlapUs(advertisedSlots,advertisedAwZeroGp2))return true;
  }
  return false;
 }
 // Remember a live rendezvous before leaving its channel; the peer may age out while we are away.
 void scheduleDiscoveryReturn(const NativeDiscoverySession &d,unsigned dest,uint32_t gp2,uint64_t now){
  if(dest==149 || dest==6){discoveryReturnNs=0;return;}
  if(radioChannel!=149 || !systemManaged || !preferWideDiscovery || !d.sharedBsd || !d.open)return;
  discoveryReturnNs=0;
  auto &flow=transferFlows[transferFlowIndex];
  if(!flow.comparable() || !flowCurrent(flow,now) || memcmp(flow.peer,transferPeer,6))return;
  // A peer can age out while we are away. Allow one more rendezvous, then require a fresh observation.
  const bool previousRendezvous=flow.sharesDiscoveryChannel;
  flow.sharesDiscoveryChannel=otherDiscoveryPeer(d,gp2,now);
  if(flow.comparison.firstUploadProbe || previousRendezvous || flow.sharesDiscoveryChannel)discoveryReturnNs=now+TransferChannelComparison::Span;
 }
 // A missing timing sample is distinct from a fresh schedule selecting discovery.
 unsigned wideTransferChannel(const NativeDiscoverySession &d,uint32_t gp2,uint64_t now,
                              const NativeChannelMask &allowed) {
  heldUploadForDiscovery=false;
  using Return=RetuneChecks::ReturnReason;
  retuneChecks.returnReason=Return::None;
  const auto home=[&](Return reason){
   if(radioChannel!=149)retuneChecks.returnReason=reason;
   return 149u;
  };
  auto &flow=transferFlows[transferFlowIndex];
  if(radioChannel==149)flow.comparison.firstUploadProbe=false;
  if(!transferRecent(now) || (radioChannel==149 && !wideTransferReady(now)))return home(Return::FlowEnded);
  // Retuning removes the peer station and its BA windows. Keep a working shared channel while this flow makes progress both ways.
  const bool comparing=flow.comparable() && flowCurrent(flow,now) && !memcmp(flow.peer,transferPeer,6);
  const bool fileUpload=comparing && flow.uploadAckBytes>=BulkTransferBytes && flow.wideRxBytes<BulkTransferBytes &&
   (flow.quic || !flow.tcpInbound);
  if(radioChannel==149 && fileUpload)flow.comparison.checkUploadReturn(now,radioRetunedNs);
  if(comparing)flow.comparison.advance(radioChannel,now,0);
  const bool keepHome=comparing && radioChannel==149 && wide80 && flow.homeCarriesTransfer(now);
  auto &comparison=flow.comparison;
  using Decision=TransferChannelComparison;
  const bool uploading=fileUpload && radioChannel==149 && wide80;
  const unsigned selected=selectPeerChannel(d,gp2,now,transferPeer,false,&allowed,0,keepHome,uploading && comparison.homeSample);
  const bool exploring=radioChannel!=149 && discoveryReturnNs;
  if(exploring && comparison.firstUploadProbe && firstUploadMustYield(d,now))return home(Return::Service);
  // One revised advertisement can top-rank another channel during a productive upload.
  // Stay only while the current primary is still usable and the same tuple is ACKing.
  if(exploring && fileUpload && allowed.has(radioChannel) &&
     !comparison.slower.has(radioChannel) &&
     (now<discoveryReturnNs || now-discoveryReturnNs<NativeDiscoverySession::TransferFlowLifetimeNs-Decision::Span) &&
     comparison.productiveExcursion(radioChannel,now,alternateUploadAckNs) && !otherPeerHandshakePending(d,now)){
   const auto *peer=peerTableFind(peers,transferPeer);
   SharedFollowerWindow current;
   if(peer && peerReady(d,transferPeer) && gp2-peer->lastSeenGp2<=kPeerTimeoutUs &&
      compatibleWindow(*peer,gp2,radioChannel,current)){
    alternateLastScheduleNs=now;
    if(selected!=radioChannel)++retuneChecks.keptProductive;
    return radioChannel;
   }
  }
  const uint32_t previous=comparison.sampledBytes[selected];
  const bool firstProbe=uploading && selected && selected!=149 && !previous && comparison.homeBytes>=BulkTransferBytes;
  if(uploading)
   comparison.firstDecision=(!comparison.homeSample || comparison.homeBytes<BulkTransferBytes)?Decision::NeedHomeSample:
    (previous?Decision::AlreadySampled:Decision::HomePreferred);
  if(comparing && allowed.has(149)){
   auto &check=flow.comparison;
   bool homeAvailable=true;
   if(selected && selected!=149){
    const auto *peer=peerTableFind(peers,transferPeer);
    SharedFollowerWindow home;
    homeAvailable=peer && compatibleWindow(*peer,gp2,149,home);
    const bool bulkOnHome=check.homeBytes>=BulkTransferBytes || (!check.roundTrip && check.bytes>=BulkTransferBytes);
    if(homeAvailable && uploading && check.homeSample && !check.slower.has(selected) && (keepHome || bulkOnHome)){
     const bool backlog=queuedUploadPair(d,now,true,firstProbe);
     if(firstProbe && !backlog)check.firstDecision=Decision::NeedBacklog;
     // A TCP loss can age out return feedback before the retransmit arrives.
     // A trial without queued payload cannot measure the alternate and destroys BA.
     if(!backlog && (keepHome || (firstProbe && !flow.quic)))return 149;
     if(firstProbe && backlog){
      if(firstUploadMustYield(d,now)){
       check.firstDecision=Decision::ServiceBusy;heldUploadForDiscovery=true;return 149;
      }
      // A busy receiver can preempt this trial; its eventual return still prices both retunes.
      check.firstDecision=Decision::ProbeSelected;check.firstUploadProbe=true;
     }else if(otherDiscoveryPeer(d,gp2,now)){
      const bool measuredFaster=!check.measuring && !check.roundTrip && previous>=BulkTransferBytes &&
       previous>check.homeBytes && previous>check.bytes;
      if(!measuredFaster || !backlog || otherPeerHandshakePending(d,now)){
       heldUploadForDiscovery=true;return 149;
      }
     }
    }
    // A measured alternate must beat a working home route even when no third peer is visible.
    if(homeAvailable && uploading && previous && check.homeSample && bulkOnHome &&
       (previous<=check.homeBytes || (!check.roundTrip && previous<=check.bytes)))return 149;
   }
   // A home-relative veto and a home baseline both require a compatible home slot.
   if(homeAvailable){
    if(check.slower.has(selected?selected:radioChannel))return home(Return::Slower);
    // Start each new comparison from a measured discovery baseline.
    if(radioChannel!=149 && selected && selected!=radioChannel)return home(Return::ScheduleChanged);
    if(radioChannel==149 && !check.homeSample)return 149;
   }
  }
  if(exploring && now>=discoveryReturnNs)return home(Return::Deadline);
  if(selected){
   if(selected==radioChannel)alternateLastScheduleNs=now;
   return selected;
  }
  return radioChannel!=149 && allowed.has(radioChannel) && peerReady(d,transferPeer) &&
         alternateLastScheduleNs && now>=alternateLastScheduleNs &&
         now-alternateLastScheduleNs<uint64_t(kPeerTimeoutUs)*1000 ? radioChannel : home(Return::NoLiveSchedule);
 }
 unsigned selectTransferChannel(const NativeDiscoverySession &d,uint32_t gp2,uint64_t now)const{
  return transferRecent(now)?selectPeerChannel(d,gp2,now,transferPeer):6;
 }
 unsigned retuneTransferChannel(const NativeDiscoverySession &d,uint32_t gp2,uint64_t now,const NativeChannelMask *allowed=nullptr){
  using Trial=TransferChannelTrial;
  auto &trial=transferChannelTrial;
  if(!transferRecent(now)){
   alternateLastScheduleNs=alternateLastRxNs=0;
   trial={};
   return 6;
  }
  if(allowed && radioChannel!=6 && !allowed->has(radioChannel))return 6;
  trial.evaluate(radioChannel,now);
  if(trial.phase==Trial::Keep6){
   if(radioChannel!=6)return 6;
   const auto candidate=selectPeerChannel(d,gp2,now,transferPeer,!trial.outbound,allowed);
   if(candidate==6 || candidate==trial.alternate)return 6;
   // A changed peer schedule can offer a different channel on this same flow.
   trial.phase=Trial::Baseline;trial.sinceNs=now;trial.bytes6=0;
   return 6;
  }
  if(radioChannel==6){
   alternateLastScheduleNs=alternateLastRxNs=0;
   // sharingd pipelines upload data before ASK is answered. Link-layer ACKs
   // on that outgoing flow cannot establish readiness for a channel move.
   if(trial.phase!=Trial::Ready || (trial.outbound && !trial.uploadBaseline))return 6;
   return selectPeerChannel(d,gp2,now,transferPeer,!trial.outbound,allowed);
  }
  if(selectPeerChannel(d,gp2,now,transferPeer,true,allowed)==radioChannel){
   alternateLastScheduleNs=now;
   return radioChannel;
  }
  // Either validated timing or a recent bulk RX packet gives the peer one
  // freshness interval to send another advertisement. TX still needs a live window.
  const auto last=alternateLastScheduleNs>alternateLastRxNs?
   alternateLastScheduleNs:alternateLastRxNs;
  return last && now>=last && now-last<uint64_t(kPeerTimeoutUs)*1000 ? radioChannel : 6;
 }
 unsigned nextFlowPacket(const NativeDiscoverySession &d,unsigned first,uint64_t now)const{
  const auto &head=d.tx[(d.txHead+first)%d.QueueCapacity];
  if(!d.sharedBsd || (head.bytes[0]&1) || quicTx(head,now) || tcpTransferTx(head,now) || serviceReply(d,head,now))return first;
  const bool tcpHandshake=airDropTcpHandshake(head);
  const int peer=d.peerIndex(head.bytes);
  if(tcpHandshake && (peer<0 || !lastTcpFlow[peer] || !transferRecent(now) ||
     !transferChannelTrial.outbound || !transferChannelTrial.quic ||
     memcmp(head.bytes,transferPeer,6)))return first;
  // The same connection carries HELLO and ASK after QUIC setup. Advance its
  // first live datagram across other flows, preserving that connection's order.
  for(unsigned i=first+1;i<d.txCount;++i){
   const auto &p=d.tx[(d.txHead+i)%d.QueueCapacity];
   if(memcmp(head.bytes,p.bytes,6) || !d.queuedPacketCurrent(p,now) || !quicTx(p,now))continue;
   const auto ports=quicPorts(p.bytes,false);
   if(tcpHandshake && ports!=transferChannelTrial.ports)continue;
   for(unsigned j=0;j<i;++j){
    const auto &earlier=d.tx[(d.txHead+j)%d.QueueCapacity];
    if(earlier.length>=62 && earlier.bytes[20]==17 &&
       !memcmp(p.bytes,earlier.bytes,6) && d.queuedPacketCurrent(earlier,now) &&
       quicPorts(earlier.bytes,false)==ports)return first;
   }
   return i;
  }
  if(tcpHandshake || !tcpFlow(head))return first;
  if(peer<0 || !lastTcpFlow[peer])return first;
  // Cyclic port-pair order. Equal ranks keep the earliest packet of that flow.
  unsigned selected=first;
  uint32_t best=UINT32_MAX;
  for(unsigned i=first;i<d.txCount;++i){
   const auto &p=d.tx[(d.txHead+i)%d.QueueCapacity];
   if(memcmp(head.bytes,p.bytes,6) || !d.queuedPacketCurrent(p,now))continue;
   const uint32_t flow=tcpFlow(p);
   if(!flow)break;
   const uint32_t rank=flow-lastTcpFlow[peer]-1u;
   if(rank<best){best=rank;selected=i;}
  }
  return selected;
 }
 // The proven upload and other traffic to the same peer can have different usable visits.
 // A peer with a closed window cannot consume the usable visit of another.
 uint32_t selectWindow(WindowSample &s,const NativeDiscoverySession &d,uint32_t gp2,uint64_t now,uint32_t uid,uint32_t horizonUs,unsigned &selected,bool firstInGrant=true,bool refilling=false){
  static_assert(NativeDiscoverySession::PeerCapacity+1<32,"peer, multicast and upload queue heads");
  uint32_t visited=0,visitedQuic=0,visitedReplies=0,best=NoVisit;selected=0;
  unsigned bestPriority=0;
  const auto &flow=transferFlows[transferFlowIndex];
  const bool upload=(flow.quic || !flow.tcpInbound) && flow.uploadAckBytes>=BulkTransferBytes && flowCurrent(flow,now) &&
   transferRecent(now) && !memcmp(flow.peer,transferPeer,6);
  const bool inbound=flow.lastBulkRxNs && bulkWindowPeer(flow.peer,now) && flowCurrent(flow,now) &&
    flow.bulkRxChannel==radioChannel && (flow.quic || flow.tcpInbound);
  for(unsigned offset=0;offset<d.txCount;++offset){
   const auto &packet=d.tx[(d.txHead+offset)%d.QueueCapacity];
   if(!d.queuedPacketCurrent(packet,now))continue;
   const bool group=(packet.bytes[0]&1)!=0;
   const int index=group?int(d.PeerCapacity):d.peerIndex(packet.bytes);
   if(index<0)continue;
   // Test the active tuple independently of background traffic to the same peer.
   // Keep its oldest packet as the candidate even when it is a retry.
   const bool sameFlow=(upload || inbound) && !group && packet.length>=62 && packet.bytes[20]==(flow.quic?17:6) &&
    !memcmp(flow.peer,packet.bytes,6) && quicPorts(packet.bytes,!flow.quic && flow.tcpInbound)==flow.ports;
   const uint32_t bit=1u<<(sameFlow?d.PeerCapacity+1:unsigned(index));
   // Before bulk confirmation, an unrelated TCP probe to this very same
   // peer must not hide the first eligible QUIC opening.
   const bool service=serviceReply(d,packet,now);
   auto &seen=service?visitedReplies:(!sameFlow && packet.bytes[20]==17 && quicTx(packet,now))?visitedQuic:visited;
   if(seen&bit)continue;
   seen|=bit;
   if(!peerReady(d,packet.bytes))continue;
   // Start an upload batch ahead of unrelated background traffic. Once it
   // finishes, ordinary FIFO service resumes for the rest of this grant.
   unsigned priority=0;
   // A sustained QUIC refill can win every grant for two seconds.
   // Rescue the oldest independent TCP head at a batch boundary only.
   // Do not reorder a tuple, or splice it into a live aggregate.
   const bool agedTcp=firstInGrant && !refilling && upload && flow.quic && !sameFlow &&
    packet.length>=74 && packet.bytes[20]==6 && !memcmp(flow.peer,packet.bytes,6) &&
    dataBe16(packet.bytes+56)==8770 && packet.at && now>=packet.at &&
    now-packet.at>=UploadFeedback::CycleNs/2;
   if(firstInGrant && inbound && sameFlow && receiveFeedback(packet,now,true))priority=3;
   else if(agedTcp)priority=2;
   else if(service || (discoveryHandshake(packet,now) && !(upload &&
           (firstInGrant || refilling) && airDropTcpHeaderFlags(packet)==2)))priority=2;
   else if((firstInGrant || refilling) && upload && sameFlow && uploadWindowPacket(packet,now))priority=1;
   if(best==0 && priority<=bestPriority)continue;
   const auto delay=dataVisitDelay(packet.bytes,gp2,now,horizonUs,nullptr,&packet,false,&d);
   if(delay<best || (delay==best && delay!=NoVisit && priority>bestPriority)){
    best=delay;selected=offset;bestPriority=priority;
    if(!best && priority>=(firstInGrant && inbound?3u:2u))break;
   }
  }
  const auto target=d.tx[(d.txHead+selected)%d.QueueCapacity].bytes;
  s={};s.gp2=gp2;s.hostNs=now;s.uid=uid;s.model=modelEpoch;s.phase=(gp2-epochGp2)%NativeSyncProfile::periodUs;
  s.queueDepth=d.txCount;s.queueOffset=selected;
  if(d.txCount)s.offeredNs=d.tx[(d.txHead+selected)%d.QueueCapacity].at;
  memcpy(s.destination,target,6);s.readyPeer=peerReady(d,target);
  s.localOpen=localDataWindowCurrent(gp2,now,!(target[0]&1));
  PeerMulticastWindow current;
  for(unsigned i=0;i<peers.count;++i){
   const auto &p=peers.peers[i];
   if(!(target[0]&1)&&memcmp(p.address,target,6))continue;
   current.consider(p,gp2,!(target[0]&1),radioChannel,(target[0]&1)!=0,bulkWindowPeer(p.address,now),
                    false,0xffff,best==0);
   if(!(target[0]&1)){
    s.syncGp2=p.syncReceivedGp2;s.delayAtPeerUs=p.timing.txDelayUs;s.awSequence=p.sync.nextAwSequence;
    s.downTu=p.sync.txDownCounter;s.streak=p.timing.streak;
    s.timingGapUs=p.timing.gapUs;s.timingReason=uint32_t(p.timing.reason);
    for(unsigned j=0;j<p.channels.count&&j<kChannelSequenceSlots;++j){
     if(p.channels.entries[j].channel==6)s.channel6Slots|=1u<<j;
     if(p.channels.entries[j].channel==149)s.channel149Slots|=1u<<j;
    }
   }
  }
  s.windowPeer=current.peer;
  s.delayUs=best;
  return s.delayUs;
 }
 bool dataClockCurrent(uint32_t gp2,uint64_t now)const{
  if(!epochHostNs||!modelCurrent(ticket.generation,now)||now<epochHostNs||now>=endNs||endNs-now<=2000000)return false;
  const uint64_t age=(now-epochHostNs)/1000;
  const uint32_t elapsed=gp2-epochGp2;
  return age<=nativeReceiveLimit(extendedScope())/1000 && elapsed<=nativeReceiveLimit(extendedScope())/1000 &&
         (age>elapsed?age-elapsed:elapsed-age)<=2048;
 }
 bool currentFollower(uint64_t now,SharedFollowerWindow &root)const{
  if(!epochHostNs||now<epochHostNs||!modelCurrent(ticket.generation,now))return false;
  return follower(epochGp2+uint32_t((now-epochHostNs)/1000),root);
 }
 // Move the next regular MIF at most one AW earlier, budgeting the previous firmware START delay.
 uint32_t idleMifRequestUs(uint32_t gp2,uint32_t dueUs,uint32_t leadUs)const{
  constexpr uint32_t aw=NativeSyncProfile::awPeriod*1024,opening=4000,minGap=8000;
  if(!advertisedSlots || !leadUs || leadUs>=aw || dueUs<=minGap || dueUs>NativeSyncProfile::periodUs)return dueUs;
  const uint32_t earliest=(dueUs>aw+minGap?dueUs-aw:minGap)+leadUs;
  const uint32_t nominal=dueUs+leadUs;
  const bool nominalLocal=!advertisedDelay(gp2+nominal);
  uint32_t jointOpening=0,peerOpening=0;
  bool keepNominal=nominalLocal;
  for(unsigned i=0;i<peers.count;++i){
   const auto &peer=peers.peers[i];SharedFollowerWindow w;
   if(w.resolvePeer(peer,gp2+nominal,radioChannel) && w.common(w.aw) &&
      (gp2+nominal-w.boundary)%aw<opening){
    if(nominalLocal)return dueUs;
    keepNominal=true;
   }
   if(!w.resolvePeer(peer,gp2+earliest,radioChannel))continue;
   const uint32_t phase=(gp2+earliest-w.boundary)%aw;
   const uint32_t aim=earliest+(opening/2+aw-phase)%aw;
   if(aim>=nominal || !w.resolvePeer(peer,gp2+aim,radioChannel) || !w.common(w.aw))continue;
   // Regular discovery frames also transmit outside advertised data slots, under the actual firmware grant.
   auto &best=advertisedDelay(gp2+aim)?peerOpening:jointOpening;
   if(aim>best)best=aim;
  }
  if(jointOpening)return jointOpening-leadUs;
  return !keepNominal && peerOpening?peerOpening-leadUs:dueUs;
 }
 bool follower(uint32_t gp2,SharedFollowerWindow &root,unsigned channel)const{
  if(systemManaged && actionUnicastAddress(requestedParent) &&
     root.resolve(peers,local,gp2,channel,selfMetric,requestedParent))return true;
  return root.resolve(peers,local,gp2,channel,selfMetric);
 }
 bool follower(uint32_t gp2,SharedFollowerWindow &root)const{return follower(gp2,root,radioChannel);}
 bool admitPeerMove(unsigned channel,uint16_t granted,uint32_t gp2,uint64_t now,bool &measure,bool liveTxBa=false,bool liveRxBa=false,bool incoming=false,bool candidateWide=true){
  const auto *peer=peerTableFind(peers,transferPeer);
  SharedFollowerWindow next,root,current;
  auto &checks=retuneChecks;
  checks.candidate=uint8_t(channel);checks.candidateMask=granted;
  checks.homeOverlapUs=checks.candidateOverlapUs=0;measure=false;
  if(!peer || !next.resolvePeer(*peer,gp2,channel)){++checks.peerTimingMissing;return false;}
  const auto period=NativeSyncProfile::periodUs,presence=unsigned(NativeSyncProfile::presence);
  const uint32_t zero=follower(gp2,root,channel)?root.boundary-(root.aw/presence)*period:
      epochGp2-(clockAwBase/presence)*period;
  const auto before=compatibleWindow(*peer,gp2,radioChannel,current)?current.overlapUs(advertisedSlots,advertisedAwZeroGp2):0;
  next.slots&=compatibleSlotMask(peer->channels,channel);
  checks.homeOverlapUs=before;checks.candidateOverlapUs=next.overlapUs(granted,zero);
  const auto &flow=transferFlows[transferFlowIndex];
  const auto &comparison=flow.comparison;
  // A short pipelined 8770 burst can already meet the file threshold.
  // Do not dismantle the wide station for a narrow trial during fresh RX
  // while the current channel has usable overlap. Recheck on silence.
  if(!candidateWide && incoming && wide80 && before && flow.tcpInbound && !flow.quic &&
     uint16_t(flow.ports)==8770 && flow.bytes>=BulkTransferBytes && flowCurrent(flow,now) &&
     !memcmp(flow.peer,transferPeer,6) && flow.bulkRxChannel==radioChannel &&
     flow.lastBulkRxNs && now>=flow.lastBulkRxNs &&
     now-flow.lastBulkRxNs<UploadFeedback::CycleNs){
   ++checks.keptProductive;return false;
  }
  // A measured loss remains relevant while the wide upload still delivers data.
  // A temporarily smaller home sample must not start the same round trip again.
  if(!candidateWide && wide80 && before && flowCurrent(flow,now) && !memcmp(flow.peer,transferPeer,6) &&
     flow.uploadAckBytes>=BulkTransferBytes && flow.wideRxBytes<BulkTransferBytes && (flow.quic || !flow.tcpInbound) &&
     comparison.trialChannel==channel && comparison.sampledBytes[channel] &&
     comparison.departureHomeBytes>=BulkTransferBytes && comparison.sampledBytes[channel]<=comparison.departureHomeBytes &&
     flow.homeUploadAckNs && now>=flow.homeUploadAckNs && now-flow.homeUploadAckNs<RetargetIntervalNs){
   ++checks.keptUploadBa;return false;
  }
  // With sparse home coverage the peer can listen in additional slots
  // outside our advertisement. Permit one priced round trip on equal
  // overlap, only for a backlogged first probe without a competing dialog.
  const bool sparseProbe=channel>14 && !candidateWide && !incoming && !liveRxBa &&
     flow.comparison.firstUploadProbe && !flow.comparison.sampledBytes[channel] &&
     checks.candidateOverlapUs==before && before>=period && before<=2*period &&
     __builtin_popcount(current.slots)<=2 &&
     __builtin_popcount(next.slots)>=__builtin_popcount(current.slots)+2;
  // A narrower probe needs room for an additional data grant before
  // dismantling a productive wide path, unless it already measured faster.
  if(!candidateWide && wide80 && before && flowCurrent(flow,now) && !memcmp(flow.peer,transferPeer,6) &&
     flow.uploadAckBytes>=BulkTransferBytes && flow.wideRxBytes<BulkTransferBytes && (flow.quic || !flow.tcpInbound) &&
     flow.comparison.homeSample && flow.comparison.homeBytes>=BulkTransferBytes &&
     flow.comparison.sampledBytes[channel]<=flow.comparison.homeBytes &&
     !sparseProbe && checks.candidateOverlapUs<before+ItlP2p::ListenerTimeEvent::BulkTxTu*1024){
   ++checks.insufficientOverlap;return false;
  }
  // A speculative round trip tears down a working BA twice. Budget one
  // peer slot per rebuild. Count peer-only upload slots as well as overlap.
  // A measured win, stalled return path or loss of home coverage can move.
  // An inbound open can race the previous upload's queued tail.
  if(incoming && before && flow.uploadAckBytes>=BulkTransferBytes && !flow.tcpInbound){
   ++checks.keptUploadBa;return false;
  }
  if((liveTxBa || liveRxBa) && before && flowCurrent(flow,now) && !memcmp(flow.peer,transferPeer,6) &&
     flow.uploadAckBytes>=BulkTransferBytes && flow.wideRxBytes<BulkTransferBytes &&
     (flow.quic || !flow.tcpInbound) && flow.homeCarriesTransfer(now) &&
     flow.comparison.sampledBytes[channel]<=flow.comparison.homeBytes &&
     (liveRxBa || (flow.comparison.homeSample && flow.comparison.homeBytes>=BulkTransferBytes &&
      checks.candidateOverlapUs<before+2*period &&
      __builtin_popcount(next.slots)<__builtin_popcount(current.slots)+2))){
   ++checks.keptUploadBa;return false;
  }
  // After probing this primary, let home rebuild BA and keep it while file ACKs advance.
  if(before && radioRetunedNs && flow.quic && flow.uploadAckBytes>=BulkTransferBytes && flow.wideRxBytes<BulkTransferBytes &&
     flow.comparison.sampledBytes[channel] && flowCurrent(flow,now) && !memcmp(flow.peer,transferPeer,6)){
   const auto progress=flow.homeUploadAckNs>radioRetunedNs?flow.homeUploadAckNs:radioRetunedNs;
   if(progress && now>=progress && now-progress<2*TransferChannelComparison::Span){
    ++checks.keptUploadBa;return false;
   }
  }
  // A speculative move tears down RX BA. Keep the home path for the same lifetime as its rate sample.
  if(before && flow.bulkRxChannel==radioChannel && flow.wideRxBytes>=BulkTransferBytes &&
     flow.rxAmpdu && flow.lastBulkRxNs && now>=flow.lastBulkRxNs &&
     now-flow.lastBulkRxNs<2*TransferChannelComparison::Span &&
     flowCurrent(flow,now) && !memcmp(flow.peer,transferPeer,6))return false;
  // With a working receive path, a phase shift shorter than one RX visit cannot buy another full visit.
  const unsigned minimumGain=before && flowCurrent(flow,now) && !memcmp(flow.peer,transferPeer,6) &&
   flow.wideRxBytes>=BulkTransferBytes ? ItlP2p::ListenerTimeEvent::DataReceiveTu*1024 : 1;
  if(checks.candidateOverlapUs>=before+minimumGain)return true;
  // An established upload can use receiver-only slots during existing control
  // visits. Compare actual ACK bytes before discarding that potential airtime.
  measure=systemManaged && preferWideDiscovery && wide80 && radioChannel==149 && transferRecent(now) &&
   flowCurrent(flow,now) && !memcmp(flow.peer,transferPeer,6) && flow.uploadAckBytes>=BulkTransferBytes &&
   flow.wideRxBytes<BulkTransferBytes && flow.comparison.homeSample && flow.comparison.homeBytes &&
   !flow.comparison.slower.has(channel) && checks.candidateOverlapUs>=ItlP2p::ListenerTimeEvent::BulkTxTu*1024 &&
   __builtin_popcount(next.slots)>__builtin_popcount(current.slots);
  if(!measure)++checks.insufficientOverlap;
  return measure;
 }
 // A data peer can use different visits from the elected synchronization root.
 uint32_t backgroundScanDelay(const NativeDiscoverySession &d,uint32_t gp2,uint32_t awayUs)const{
  SharedFollowerWindow windows[kMaxPeers+1];
  if(!follower(gp2,windows[0]))return 0;
  unsigned count=1;
  for(unsigned i=0;i<peers.count;++i){
   const auto &peer=peers.peers[i];
   const auto index=d.peerIndex(peer.address);
   if(index>=0 && d.peers[index].published && d.peers[index].key.epoch==modelEpoch &&
      d.peers[index].key.generation==ticket.generation &&
      windows[count].resolvePeer(peer,gp2,radioChannel))++count;
  }
  uint32_t offset=0;
  // Each advance rejects the earlier starts for at least one peer.
  for(unsigned i=0;i<count;){
   const auto next=windows[i].scanDelayFrom(gp2,awayUs,offset);
   if(next==SharedFollowerWindow::NoScanGap)return windows[0].scanDelay(gp2,awayUs);
   if(next==offset){++i;continue;}
   offset=next;i=0;
  }
  return offset;
 }
 // Keep listening during discovery or when a peer's schedule needs reacquisition.
 // During bulk RX, start the ROC early enough for its firmware admission delay.
 bool receiveVisitDue(uint64_t now,uint32_t leadUs)const{
  SharedFollowerWindow root;
  if(!currentFollower(now,root))return true;
  const uint32_t gp2=epochGp2+uint32_t((now-epochHostNs)/1000);
  for(unsigned i=0;i<peers.count;++i){
   const auto &peer=peers.peers[i];WindowPrediction next;
   if(!peer.timing.consistent||peer.timing.streak<2||peer.sync.awPeriod!=NativeSyncProfile::awPeriod||
      peer.sync.presenceMode!=NativeSyncProfile::presence||!scheduleConsistentWithSync(peer.sync,peer.channels)||
      !predictWindowWithTxDelay(peer.sync,peer.syncReceivedGp2,gp2,NativeSyncProfile::periodUs*kChannelSequenceSlots,
          peer.timing.txDelayUs,next))return true;
   const unsigned current=(uint16_t(next.nextBoundarySequence-peer.sync.presenceMode)/peer.sync.presenceMode)%kChannelSequenceSlots;
   if(peer.channels.entries[current].channel==radioChannel)return true;
   for(unsigned ahead=1;ahead<kChannelSequenceSlots;++ahead){
    if(next.waitMicroseconds+(ahead-1)*NativeSyncProfile::periodUs>leadUs)break;
    if(peer.channels.entries[(current+ahead)%kChannelSequenceSlots].channel==radioChannel)return true;
   }
  }
  return false;
 }
 static constexpr uint32_t LocalVisitGuardUs=5120;
 static uint32_t localVisitDelay(uint32_t elapsed){
  constexpr uint32_t period=NativeSyncProfile::periodUs,guard=LocalVisitGuardUs;
  const uint32_t phase=elapsed%period;
  if(phase<guard)return guard-phase;
  return phase+2000<period-guard?0:period-phase+guard;
 }
 void controlAired(const SelfControlEvidence &proof){
  constexpr uint32_t period=NativeSyncProfile::periodUs;
  const unsigned slot=proof.currentAw/NativeSyncProfile::presence;
  advertisedAwZeroGp2=proof.nextBoundaryGp2-(slot+1)*period;
  advertisedSlots=proof.availableSlots;
 }
 void advertisedWindow(uint32_t gp2,uint32_t &start,uint16_t &aw)const{
  constexpr uint32_t period=NativeSyncProfile::periodUs;
  const uint32_t elapsed=gp2-advertisedAwZeroGp2;
  start=gp2-elapsed%period;
  aw=uint16_t((elapsed/period)*NativeSyncProfile::presence);
 }
 // The cycle divides the 32-bit GP2 wrap. Use the clock of the last completed
 // control frame even if a new election parent is selected before the next one.
 uint32_t advertisedDelay(uint32_t gp2,uint32_t *remaining=nullptr)const{
  if(remaining)*remaining=NoVisit;
  if(advertisedSlots==0xffff)return 0;
  if(!advertisedSlots)return NoVisit;
  constexpr uint32_t period=NativeSyncProfile::periodUs;
  const uint32_t elapsed=gp2-advertisedAwZeroGp2,slot=(elapsed/period)%16;
  const bool open=advertisedSlots&(1u<<slot);
  if(open&&!remaining)return 0;
  uint32_t span=period-elapsed%period;
  for(unsigned ahead=1;ahead<16;++ahead){
   if(bool(advertisedSlots&(1u<<((slot+ahead)%16)))!=open)break;
   span+=period;
  }
  if(open){*remaining=span;return 0;}
  return span;
 }
 bool localDataWindowCurrent(uint32_t gp2,uint64_t now,bool unicast)const{
  if(advertisedDelay(gp2))return false;
  SharedFollowerWindow root;
  if(follower(gp2,root))return dataClockCurrent(gp2,now)&&(unicast||!localVisitDelay(gp2-root.boundary));
  return dataClockCurrent(gp2,now)&&!localVisitDelay(gp2-epochGp2);
 }
 // Look ahead only across the RX visit we would otherwise start. Never use a
 // prediction as START authority. A zero lookahead tests the actual instant.
 uint32_t dataVisitDelay(const uint8_t *destination,uint32_t gp2,uint64_t now,uint32_t horizonUs,
                         uint32_t *peerRemaining=nullptr,const NativeDiscoverySession::Packet *packet=nullptr,bool receiveReservation=false,
                         const NativeDiscoverySession *session=nullptr,bool baAnswer=false)const{
  const bool unicast=!(destination[0]&1);
  unsigned first=0,limit=peers.count;
  if(unicast){
   while(first<limit && memcmp(peers.peers[first].address,destination,6))++first;
   if(first==limit)return NoVisit;
   limit=first+1;
  }
  const auto &schedule=peers.peers[first].channels;
  bool peerWindowEligible=packet && systemManaged && unicast && schedule.encoding==3 &&
   !(transferRate.channel==radioChannel && transferRate.unsupported) &&
   !memcmp(packet->bytes,destination,6);
  const bool service=peerWindowEligible && session && serviceReply(*session,*packet,now);
  const bool bulk=peerWindowEligible && (uploadWindowPacket(*packet,now) || receiveFeedback(*packet,now,true));
  const bool idleQuic=peerWindowEligible && packet->sparseQuic && quicTx(*packet,now);
  const auto peerOpening=[&](uint64_t at){
   if(!idleQuic)return false;
   if(!packet->softwareRetries && !(packet->bytes[62]&0x80))return true;
   return quicOpeningPacket(packet->bytes,quicPayload(packet->bytes,packet->length),at);
  };
  const bool idleOpening=peerOpening(now);
  peerWindowEligible=service || bulk || idleOpening;
  // An empty receive grant carries no frame. Use the active receiver's actual
  // channel and peer window; any later transmission still checks its own packet.
  const bool listen=receiveReservation && !packet && systemManaged && unicast && schedule.encoding==3 &&
   !memcmp(destination,transferPeer,6);
  // The caller verifies the installed reply dialog and the real firmware grant.
  const bool answer=baAnswer && !packet && systemManaged && unicast && schedule.encoding==3;
  peerWindowEligible|=listen || answer;
  const uint16_t allowedSlots=peerWindowEligible?compatibleSlotMask(schedule,radioChannel):0xffff;
  bool scheduled=false;
  for(uint32_t offset=0;offset<=horizonUs;){
   const uint64_t at=now+uint64_t(offset)*1000;
   const uint32_t clock=gp2+offset,elapsed=clock-epochGp2;
   if(!dataClockCurrent(clock,at))break;
   uint32_t localRemaining;
   const auto localDelay=advertisedDelay(clock,&localRemaining);
   // Revalidate at the predicted opening as well as at START and descriptor publication.
   const bool receiverWindow=localDelay!=NoVisit && (answer || (service && serviceReply(*session,*packet,at)) ||
    ((listen || bulk) && transferRecent(at) && flowCurrent(transferFlows[transferFlowIndex],at) &&
     (listen || uploadWindowPacket(*packet,at) || receiveFeedback(*packet,at,true))));
   const bool opening=localDelay && localDelay!=NoVisit && !receiverWindow && peerWindowEligible && idleOpening && peerOpening(at);
   if(localDelay && !receiverWindow && !opening){
    if(localDelay==NoVisit || localDelay>horizonUs-offset)break;
    offset+=localDelay;continue;
   }
   PeerMulticastWindow visit;
   for(unsigned i=first;i<limit;++i){
    visit.consider(peers.peers[i],clock,unicast,radioChannel,!unicast,bulkWindowPeer(destination,at),opening,
                   localDelay || peers.peers[i].timing.stableSlots?allowedSlots:0xffff,receiverWindow);
   }
   scheduled|=visit.hasSchedule;
   SharedFollowerWindow root;
   const bool following=follower(clock,root);
   const uint32_t phase=following?clock-root.boundary:elapsed;
   uint32_t delay=following&&unicast?0:localVisitDelay(phase);
   if(visit.peer){if(!delay){
    if(peerRemaining){
     const auto leaseUs=(endNs-at)/1000;
     *peerRemaining=leaseUs<visit.remaining?uint32_t(leaseUs):visit.remaining;
     if(!receiverWindow && !opening && localRemaining<*peerRemaining)*peerRemaining=localRemaining;
     if(!localDelay && receiverWindow && allowedSlots!=0xffff && localRemaining<*peerRemaining){
      // Only the extension beyond our advertised slot needs peer-only permission.
      PeerMulticastWindow extra;
      extra.consider(peers.peers[first],clock,true,radioChannel,false,bulkWindowPeer(destination,at),false,allowedSlots,receiverWindow);
      const auto usable=localRemaining>extra.remaining?localRemaining:extra.remaining;
      if(usable<*peerRemaining)*peerRemaining=usable;
     }
     if(!(following&&unicast)){
      const auto localUs=NativeSyncProfile::periodUs-LocalVisitGuardUs-phase%NativeSyncProfile::periodUs;
      if(localUs<*peerRemaining)*peerRemaining=localUs;
     }
    }
    return offset;
   }}
   else if(!unicast&&!scheduled){
    uint64_t close=0;
    if(NativeDiscoverySession::window(following?(root.aw/NativeSyncProfile::presence)*NativeSyncProfile::periodUs+phase:elapsed,at,endNs,close))return offset;
    // Only the native mDNS queue can supply group traffic. Advance to the
    // guarded interior of the next Beta multicast slot (0 or 10).
    constexpr uint32_t period=NativeSyncProfile::periodUs,guard=16*1024+2048;
    const uint32_t slot=following?(root.aw/NativeSyncProfile::presence)%16:(elapsed/period)%16,phase=following?clock-root.boundary:elapsed%period;
    if((slot==0||slot==10)&&phase<guard)delay=guard-phase;
    else delay=((slot<10?10:16)-slot)*period-phase+guard;
   }else{
    const auto next=localDelay && localDelay<visit.nextCheckUs?localDelay:visit.nextCheckUs;
    if(next==NoVisit)break;
    if(next>delay)delay=next;
   }
   if(!delay||delay>horizonUs-offset)break;
   offset+=delay;
  }
  return NoVisit;
 }
 void bulkUploadAcked(unsigned durationTu,uint64_t submitted){
  // A successful long upload breaks the refusal streak. Keep the ordinary
  // receive deadline and ignore delayed receipts from before the retry.
  if(durationTu!=ItlP2p::ListenerTimeEvent::BulkTxTu || !uploadBulkRetryNs || submitted<uploadBulkRetryNs)return;
  if(submitted<bulkRetryNs)++uploadCooldownResets;
  uploadBulkRetryNs=0;
 }
 // A long grant which carried an acknowledged download reply also breaks
 // the refusal streak. A short grant or a receipt predating the retry cannot.
 void bulkFeedbackAcked(unsigned durationTu,uint64_t submitted){
  if(!uploadBulkRetryNs || submitted<uploadBulkRetryNs ||
     durationTu!=ItlP2p::ListenerTimeEvent::BulkTxTu)return;
  if(submitted<bulkRetryNs)++feedbackRecoveries;
  uploadBulkRetryNs=0;
 }
 void recordBulkRefusal(uint64_t now,const ItlP2p::ListenerTimeEvent::Event &visit,bool control){
  if(visit.requestedNs && now>=visit.requestedNs)refusedWaitNs+=now-visit.requestedNs;
  if(visit.phase==ItlP2p::ListenerTimeEvent::CancelledBeforeStart)++refusedBeforeStart;
  if(control)++refusedControl;
  bulkStartRefused(now);
 }
 void bulkStartRefused(uint64_t now){
  ++bulkStartRefusals;
  // A refusal applies to this request. Allow one later peer slot to host a
  // confirmed upload. Consecutive refusals within a sequence restore the full cooldown.
  uploadBulkRetryNs=now+(uploadBulkRetryNs && now<bulkRetryNs?UploadFeedback::CycleNs:uint64_t(NativeSyncProfile::periodUs)*1000);
  bulkRetryNs=now+UploadFeedback::CycleNs;
 }
 bool replyPending(const NativeDiscoverySession &d,uint64_t now)const{
  const auto &flow=transferFlows[transferFlowIndex];
  if(flow.lastBulkRxNs && now>=flow.lastBulkRxNs && now-flow.lastBulkRxNs<UploadFeedback::CycleNs)return false;
  return !d.txCount && reply.acked && now>=reply.acked && reply.current(now) && reply.channel==radioChannel &&
   (!bulkWindowPeer(transferPeer,now) || !memcmp(reply.peer,transferPeer,6)) && peerReady(d,reply.peer);
 }
 // Use otherwise idle common time for one schedule cycle after sending a SYN.
 uint32_t synWindowRemaining(const NativeDiscoverySession &d,uint32_t gp2,uint64_t now)const{
  if(bulkWindowPeer(transferPeer,now))return 0;
  uint32_t longest=0;
  for(unsigned i=0;i<d.peerCapacity();++i){
   const auto &wait=synWait[i];
   const auto &peer=d.peers[i];
   if(wait.connected || !wait.current(modelEpoch,now) || wait.channel!=radioChannel || peer.retiring ||
      memcmp(peer.key.mac,wait.peer,6) || !peerReady(d,wait.peer))continue;
   uint32_t left=0;
   if(dataVisitDelay(wait.peer,gp2,now,0,&left))continue;
   const auto budget=(UploadFeedback::CycleNs-(now-wait.sent))/1000;
   if(left>budget)left=uint32_t(budget);
   if(left>longest)longest=left;
  }
  return longest;
 }
 uint32_t receiveWindowRemaining(const NativeDiscoverySession &d,uint32_t gp2,uint64_t now,
                                 const NativeDiscoverySession::Packet *feedback=nullptr)const{
  const auto &flow=transferFlows[transferFlowIndex];
  if(!systemManaged || !preferWideDiscovery || ticket.homePhy==ItlP2p::Invalid || !d.open || !d.sharedBsd)return 0;
  // Only use otherwise idle, mutually advertised time. Never widen TX eligibility for a reply.
  if(!feedback && replyPending(d,now)){
   uint32_t left=0;
   if(!dataVisitDelay(reply.peer,gp2,now,0,&left) && left)return left;
  }
  if(!feedback){
   const auto left=synWindowRemaining(d,gp2,now);
   if(left)return left;
  }
  // A drained TX queue may still be waiting for the peer's cumulative
  // TCP ACK. Only count bytes confirmed by firmware, never offered data.
  if(!feedback && !d.txCount && wide80 && radioChannel==149 &&
     flow.uploadFeedbackCurrent(now) &&
     transferRecent(now) && !memcmp(flow.peer,transferPeer,6) &&
     flowCurrent(flow,now) && peerReady(d,flow.peer)){
   uint32_t left=0;
   if(!dataVisitDelay(flow.peer,gp2,now,0,&left)){
    const auto budget=(UploadFeedback::CycleNs-(now-flow.txFeedbackNs))/1000;
    return left>budget?uint32_t(budget):left;
   }
  }
  if((flow.quic?flow.wideRxBytes<BulkTransferBytes:(!flow.tcpInbound || flow.bytes<BulkTransferBytes)) ||
     flow.bulkRxChannel!=radioChannel || !flow.lastBulkRxNs || now<flow.lastBulkRxNs ||
     !transferRecent(now) || memcmp(flow.peer,transferPeer,6) ||
     !flowCurrent(flow,now) || !peerReady(d,flow.peer))return 0;
  const auto age=now-flow.lastBulkRxNs;
  const bool live=bulkWindowPeer(flow.peer,now) && age<UploadFeedback::CycleNs;
  // After a QUIC burst or a confirmed TCP gap, listen in common slots
  // through a bounded retry gap. Feedback TX and peer-only slots still need
  // current bulk activity, and an old agreement alone cannot reserve time.
  if(!live){
   if(feedback || age>=3*UploadFeedback::CycleNs)return 0;
   if(flow.quic){
    if(flow.quicReopening || !flow.rxAmpdu || flow.uploadAckBytes>=BulkTransferBytes)return 0;
   }else if(d.txCount || !flow.tcpGapCurrent(now))return 0;
  }
  uint32_t remaining=0;
  return dataVisitDelay(flow.peer,gp2,now,0,&remaining,feedback,live && !feedback)==0?remaining:0;
 }
 bool awaitReceiveFeedback(const NativeDiscoverySession &d,const ItlP2p::ListenerTimeEvent &lease,uint64_t now){
  if(d.txCount || !epochHostNs || now<epochHostNs || !lease.same(ticket) ||
     !lease.eventCompletionInWindow(lease.uid(),now,2))return false;
  const auto gp2=epochGp2+uint32_t((now-epochHostNs)/1000);
  if(!receiveWindowRemaining(d,gp2,now))return false;
  const auto started=lease.events[lease.count-1].startNs;
  if(feedbackHoldStartNs!=started){
   feedbackHoldStartNs=started;++feedbackHolds;
   if(wide80 && radioChannel==149 && transferFlows[transferFlowIndex].uploadFeedbackCurrent(now))++tcpUploadHolds;
  }
  return true;
 }
 // MIF alignment and grant sizing must see the same oldest live packet of this tuple.
 unsigned nextTransferPacket(const NativeDiscoverySession &d,uint64_t now,unsigned from=0,bool fullUpload=false)const{
  const auto &flow=transferFlows[transferFlowIndex];
  if(transferRecent(now) && flowCurrent(flow,now))for(unsigned i=from;i<d.txCount;++i){
   const auto &p=d.tx[(d.txHead+i)%d.QueueCapacity];
   if(p.length>=62 && p.bytes[20]==(flow.quic?17:6) && !memcmp(p.bytes,flow.peer,6) &&
      quicPorts(p.bytes,!flow.quic && flow.tcpInbound)==flow.ports && d.queuedPacketCurrent(p,now) &&
      (!fullUpload || (uploadWindowPacket(p,now) && bulkTxPacket(p,now))))return i;
  }
  return d.txCount;
 }
 uint32_t uploadBaVisitDelay(const NativeDiscoverySession &d,const uint8_t *destination,uint32_t gp2,uint64_t now,
                            uint32_t *remaining=nullptr)const{
  const auto offset=nextTransferPacket(d,now);
  if(offset<d.txCount){
   const auto &p=d.tx[(d.txHead+offset)%d.QueueCapacity];
   if(!memcmp(p.bytes,destination,6) && uploadWindowPacket(p,now))
    return dataVisitDelay(destination,gp2,now,0,remaining,&p,false,&d);
  }
  return dataVisitDelay(destination,gp2,now,0,remaining);
 }
 bool bulkTxVisitFits(const NativeDiscoverySession &d,unsigned selected,uint32_t gp2,uint64_t now,uint32_t lead=0,bool allowLead=false,bool control=false,bool *extended=nullptr)const{
  using Event=ItlP2p::ListenerTimeEvent;
  const unsigned maxDelay=Event::DurationTu*1024;
  if(!systemManaged || !d.open || !d.sharedBsd || ticket.homePhy==ItlP2p::Invalid || lead>maxDelay)return false;
  const auto required=Event::BulkTxTu*1024+maxDelay-lead;
  if(!d.txCount)return receiveGrantFits(d,gp2,now,lead);
  if(selected>=d.txCount)return false;
  const auto &p=d.tx[(d.txHead+selected)%d.QueueCapacity];
  if(!d.queuedPacketCurrent(p,now))return false;
  if(receiveBulkRetryReady(now) && receiveFeedback(p,now,true)){
   const auto start=now+uint64_t(lead)*1000;
   const unsigned horizon=allowLead?maxDelay:0;
   const auto delay=dataVisitDelay(p.bytes,gp2+lead,start,horizon,nullptr,&p);
   if(delay<=horizon && receiveFeedback(p,start+uint64_t(delay)*1000,true) &&
      receiveWindowRemaining(d,gp2+lead+delay,start+uint64_t(delay)*1000,&p)>=Event::BulkTxTu*1024-delay)return true;
  }
  if(preferWideDiscovery && receiveBulkRetryReady(now) && !bulkWindowPeer(transferPeer,now) &&
     outgoingOpen(p) && peerReady(d,p.bytes)){
   uint32_t left=0;
   return !dataVisitDelay(p.bytes,gp2+lead,now+uint64_t(lead)*1000,0,&left) && left>=required;
  }
  if(d.txCount<2)return false;
  if(now<bulkRetryNs && (now<uploadBulkRetryNs || !uploadWindowPacket(p,now)))return false;
  if(!bulkWindowPeer(p.bytes,now) || !peerReady(d,p.bytes))return false;
  if(!aggregateTxPacket(p,now)){
   // Keep a short upload head in order and size its grant for the next file packet.
   if(!uploadWindowPacket(p,now) || selected+1>=d.txCount)return false;
   if(nextTransferPacket(d,now,selected+1,true)==d.txCount)return false;
  }
  uint32_t remaining=0;
  // Plan at the same predicted START as selectWindow, allowing for the latest legal START.
  // A due control frame can open the grant just before the peer returns.
  // Reserve the longer visit only if its data-bearing remainder fits the peer window.
  // A due control must open a visit anyway. Reuse its second half for a
  // confirmed upload when a separate short visit would end before the AW.
  // Allow a poll plus a full retry lifetime under both START and request clocks.
  constexpr unsigned longUs=Event::BulkTxTu*1024;
  constexpr unsigned margin=Event::GuardUs+2000;
  const unsigned leadCost=lead>Event::GuardUs?lead:Event::GuardUs;
  const bool extend=control && allowLead && leadCost+margin+maxDelay<longUs &&
    now>=bulkRetryNs && !firstUploadMustYield(d,now);
  const uint32_t lookahead=allowLead && uploadWindowPacket(p,now)?
      (extend?longUs-leadCost-margin:maxDelay):0;
  const auto delay=dataVisitDelay(p.bytes,gp2+lead,now+uint64_t(lead)*1000,lookahead,&remaining,&p);
  // For an established upload size the request at predicted START. A late
  // START still has to fit the live peer and firmware deadlines at every post.
  const unsigned span=(now>=bulkRetryNs || !uploadBulkRetryNs) && uploadWindowPacket(p,now)?Event::BulkTxTu*1024:required;
  const bool fits=delay<=lookahead && remaining>=span-delay;
  if(extended)*extended=fits && delay>maxDelay;
  return fits;
 }
 // Align a periodic control grant to the next upload opening. Neither
 // repeated wakes nor the other control kind may extend its original budget.
 uint32_t uploadControlDelayUs(const NativeDiscoverySession &d,uint64_t now,uint32_t lead,
                               unsigned kind=BoundedControlSchedule::Mif)const{
  const bool psf=kind==BoundedControlSchedule::Psf;
  if(psf ? !schedule.psf : kind!=BoundedControlSchedule::Mif)return 0;
  const auto due=psf?schedule.nextPsf:schedule.nextMif;
  const auto other=psf?schedule.nextMif:schedule.nextPsf;
  using Event=ItlP2p::ListenerTimeEvent;
  constexpr unsigned grantUs=Event::DurationTu*1024;
  constexpr unsigned usableUs=grantUs-Event::GuardUs;
  if(!systemManaged || !d.open || !d.sharedBsd || !d.mifService.sent || d.txCount<2 ||
     !epochHostNs || now<epochHostNs || lead>grantUs || now<due ||
     now-due>=uint64_t(usableUs)*1000)return 0;
  const auto offset=nextTransferPacket(d,now);
  if(offset==d.txCount)return 0;
  const auto &p=d.tx[(d.txHead+offset)%d.QueueCapacity];
  if(!uploadWindowPacket(p,now) || !peerReady(d,p.bytes) || firstUploadMustYield(d,now))return 0;
  const auto clock=epochGp2+uint32_t((now-epochHostNs)/1000);
  const auto elapsed=(now-due)/1000;
  const auto maxWait=uint32_t(usableUs-elapsed);
  // Allow time to submit the MIF ahead of the peer's opening, while keeping
  // most of the grant available for data. Keep the original half-grant
  // fallback when the closer alignment would miss the control deadline.
  constexpr unsigned earlyUs=Event::GuardUs/2;
  const auto delay=dataVisitDelay(p.bytes,clock+lead,now+uint64_t(lead)*1000,maxWait+usableUs/2,nullptr,&p);
  if(delay==NoVisit || delay<=earlyUs)return 0;
  const auto untilOther=other>now?(other-now-1)/1000:0;
  const auto budget=untilOther<maxWait?uint32_t(untilOther):maxWait;
  const auto wait=delay-earlyUs<=budget?delay-earlyUs:delay>usableUs/2?delay-usableUs/2:0;
  const auto request=now+uint64_t(wait)*1000;
  if(!wait || wait>budget || request-due>uint64_t(usableUs)*1000)return 0;
  return wait;
 }
 // Size a control grant for the first queued packet of the active transfer.
 // An unrelated queue head can use the same grant if it is ready at START.
 bool controlBulkVisitFits(const NativeDiscoverySession &d,uint32_t gp2,uint64_t now,uint32_t lead,bool *extended=nullptr)const{
  if(!transferRecent(now) || !flowCurrent(transferFlows[transferFlowIndex],now))return false;
  const auto offset=nextTransferPacket(d,now);
  if(offset==d.txCount)return receiveGrantFits(d,gp2,now,lead);
  if(bulkTxVisitFits(d,offset,gp2,now,lead,true,true,extended))return true;
  return receiveGrantFits(d,gp2,now,lead,true);
 }
 // Offer one otherwise unassigned native slot only after an actual receive grant on this PHY.
 bool sparseReceiveCurrent(uint64_t now)const{
  const auto &f=transferFlows[transferFlowIndex];
  return wide80 && (f.quic ? f.wideRxBytes>=BulkTransferBytes && !f.quicReopening : f.tcpInbound) && f.bulkRxChannel==radioChannel &&
   f.sparseReceiveNs && now>=f.sparseReceiveNs && now-f.sparseReceiveNs<2*UploadFeedback::CycleNs &&
   bulkWindowPeer(f.peer,now) && flowCurrent(f,now);
 }
 bool receiveGrantCurrent(const NativeDiscoverySession &d,const ItlP2p::ListenerTimeEvent &lease,uint64_t plannedAt)const{
  using Event=ItlP2p::ListenerTimeEvent;
  if(!lease.same(ticket) || !lease.eventSubmissionCurrent(lease.uid(),2))return false;
  const auto &v=lease.events[lease.count-1];
  return v.startNs>=plannedAt && Event::read(v.add+28)==Event::BulkTxTu && sparseReceiveCurrent(v.startNs) &&
   receiveWindowRemaining(d,v.startGp2,v.startNs)>=Event::BulkTxTu*1024;
 }
 uint16_t extraReceiveSlot(uint16_t idle,uint32_t zero,uint32_t gp2,uint64_t now){
  const auto &f=transferFlows[transferFlowIndex];
  if(!idle || !sparseReceiveCurrent(now) || !f.extraGrantNs || now<f.extraGrantNs ||
     now-f.extraGrantNs>=2*UploadFeedback::CycleNs || f.extraGrantChannel!=radioChannel)return 0;
  const auto cycleUs=uint32_t(UploadFeedback::CycleNs/1000);
  const auto shift=(zero-f.extraGrantZero)%cycleUs;
  if(shift>2048 && cycleUs-shift>2048)return 0;
  const uint16_t bit=uint16_t(1u<<(((f.extraGrantGp2-zero)/NativeSyncProfile::periodUs)%16));
  if(!(idle&bit))return 0;
  const auto peer=peerTableFind(peers,f.peer);
  SharedFollowerWindow w;
  if(!peer || peer->channels.encoding!=3 || !compatibleWindow(*peer,gp2,radioChannel,w))return 0;
  return w.overlapUs(bit,zero)>=ItlP2p::ListenerTimeEvent::BulkTxTu*1024?bit:0;
 }
 void noteExtraReceiveGrant(uint16_t idle,uint32_t gp2,uint64_t now){
  const auto midpoint=gp2+ItlP2p::ListenerTimeEvent::BulkTxTu*512;
  const uint16_t bit=uint16_t(1u<<(((midpoint-advertisedAwZeroGp2)/NativeSyncProfile::periodUs)%16));
  if(!(idle&bit) || !sparseReceiveCurrent(now))return;
  const auto previous=extraReceiveSlot(idle,advertisedAwZeroGp2,gp2,now);
  if(previous && previous!=bit)return;
  auto &flow=transferFlows[transferFlowIndex];
  flow.extraGrantNs=now;flow.extraGrantGp2=midpoint;flow.extraGrantChannel=radioChannel;flow.extraGrantZero=advertisedAwZeroGp2;
 }
 bool receiveBulkRetryReady(uint64_t now)const{
  if(now>=bulkRetryNs)return true;
  if(now<uploadBulkRetryNs)return false;
  if(sparseReceiveCurrent(now))return true;
  // A dense peer also needs feedback after a refusal. Require fresh
  // aggregate traffic on this PHY after the missed request. This confers
  // no additional advertised slots and leaves the full overlap check intact.
  const auto &f=transferFlows[transferFlowIndex];
  return wide80 && f.rxAmpdu && f.bulkRxChannel==radioChannel &&
     (f.quic?(!f.quicReopening && f.wideRxBytes>=BulkTransferBytes):f.tcpInbound && f.bytes>=BulkTransferBytes) &&
     f.lastBulkRxNs && now>=f.lastBulkRxNs && now-f.lastBulkRxNs<uint64_t(NativeSyncProfile::periodUs)*1000 &&
     bulkRetryNs>=UploadFeedback::CycleNs && f.lastBulkRxNs>bulkRetryNs-UploadFeedback::CycleNs &&
     bulkWindowPeer(f.peer,now) && flowCurrent(f,now);
 }
 bool receiveGrantFits(const NativeDiscoverySession &d,uint32_t gp2,uint64_t now,uint32_t lead,
                       bool activeReceiveOnly=false)const{
  using Event=ItlP2p::ListenerTimeEvent;
  const unsigned maxDelay=Event::DurationTu*1024;
  if(!receiveBulkRetryReady(now) || lead>maxDelay)return false;
  const auto &flow=transferFlows[transferFlowIndex];
  const bool receivingAggregate=flow.rxAmpdu &&
   (flow.quic ? flow.wideRxBytes>=BulkTransferBytes : flow.tcpInbound && flow.bytes>=BulkTransferBytes) &&
   flow.bulkRxChannel==radioChannel && flow.lastBulkRxNs && now>=flow.lastBulkRxNs &&
   now-flow.lastBulkRxNs<UploadFeedback::CycleNs && flowCurrent(flow,now);
  // For sustained RX, size at the measured START like upload. Credit for an
  // extra advertised slot still requires a full overlap at the real START.
  if(activeReceiveOnly && !receivingAggregate)return false;
  const auto required=Event::BulkTxTu*1024+(receivingAggregate && lead && (now>=bulkRetryNs || (!uploadBulkRetryNs && sparseReceiveCurrent(now)))?0:maxDelay-lead);
  return receiveWindowRemaining(d,gp2+lead,now+uint64_t(lead)*1000)>=required;
 }
 bool dataWindowCurrent(uint32_t gp2,uint64_t now,uint32_t *peerRemaining=nullptr,const NativeDiscoverySession *session=nullptr)const{
  return dataPrepared&&frameBytes>=80&&(!(frame[4]&1)||mdnsMulticastFrame(frame,frameBytes))&&
         dataVisitDelay(frame+4,gp2,now,0,peerRemaining,&claimedTx,false,session)==0;
 }
 // This only classifies evidence; the runtime must also prove current STA/ledger and idle DMA.
 bool lateTxSuccess(const ItlP2p::ListenerTimeEvent &lease,const ItlP2p::SharedManagementTx &r)const{
  using Event=ItlP2p::ListenerTimeEvent;
  if(r.owner.queue==19||!lease.count||!lease.same(ticket)||lease.physicalStops||r.error!=131||
     r.residencyEventScope!=2||r.residencyRevoked||r.residencyCompletion||r.flushSubmittedNs||
     !r.reclaimedResponseCurrent(ticket.generation,ticket.dmaEpoch,ticket.serial)||
     (r.status&255)!=IWM_TX_STATUS_SUCCESS)return false;
  const auto &e=lease.events[lease.count-1];
  if(!e.uidKnown||e.uid!=r.residencyUid||Event::read(e.add+8)!=9||e.add[33]||
     e.starts!=1||e.failures||e.fragmentFaults||e.unexpectedFragments||e.notificationDropped||
     e.flushAttempted||e.endWhilePending||!e.startNs||r.submittedNs<e.startNs||
     r.completedNs<r.submittedNs)return false;
  const uint64_t duration=uint64_t(Event::read(e.add+28))*1024000;
  // Submission remains bounded. The host can process an owned TX success after
  // the nominal deadline but before processing the firmware's END notification.
  return r.submittedNs-e.startNs<duration && r.completedNs-e.startNs>=duration &&
         ((e.phase==Event::Running&&!e.ends)||(e.phase==Event::Ended&&e.ends==1&&r.completedNs<e.endNs));
 }
 bool matchedTxEnd(const ItlP2p::ListenerTimeEvent &lease,const ItlP2p::SharedManagementTx &r,bool data,bool aggregate)const{
  if(data?(r.frameControl!=8 || r.frameBytes<80):(r.frameControl!=0xd0 || r.frameBytes!=frameBytes))return false;
  if(!lease.same(ticket)||lease.blocked()||lease.physicalStops||!lease.count||
     !r.reclaimedResponseCurrent(ticket.generation,ticket.dmaEpoch,ticket.serial)||
     r.error!=131||r.residencyEventScope!=2||r.residencyCompletion||r.residencyReceiveRequired||
     (!aggregate && ((r.status&255)!=0x8e || !r.residencyRevoked)))return false;
  const auto &e=lease.events[lease.count-1];const auto &ack=e.flushReceipt;
  if(e.phase!=ItlP2p::ListenerTimeEvent::Ended||!e.uidKnown||e.uid!=r.residencyUid||
     ItlP2p::ListenerTimeEvent::read(e.add+8)!=9||e.starts!=1||e.ends!=1||
     (e.failures && !(data && lease.failedTxEndOnly()))||e.fragmentFaults||
     e.unexpectedFragments||e.notificationDropped||!e.endWhilePending||
     !e.startNs||r.submittedNs<e.startNs||r.submittedNs>=e.endNs||r.completedNs<e.endNs)return false;
  // The entire ring can retire between END and the worker waking to request a flush.
  if(aggregate && !e.flushAttempted)return !e.flushReason && !r.flushSubmittedNs && !ack.replies && !ack.error;
  if(e.flushAttempted!=1||e.flushReason!=1||
     ack.error||ack.replies!=1||ack.bytes!=8||ack.slot==ItlP2p::Invalid||
     ItlP2p::ListenerTimeEvent::read(e.flush)!=(1u<<r.owner.queue)||ItlP2p::ListenerTimeEvent::read(e.flush+4)!=2||
     r.flushSubmittedNs<e.endNs||(!aggregate && r.completedNs<r.flushSubmittedNs))return false;
  const auto p=reinterpret_cast<const iwm_rx_packet*>(ack.packet);
  return p->hdr.code==0x1e&&!p->hdr.flags&&p->hdr.qid==ack.queue&&p->hdr.idx==ack.slot&&iwm_rx_packet_payload_len(p)==0;
 }
 bool reclaimedTxEnd(const ItlP2p::ListenerTimeEvent &lease,const ItlP2p::SharedManagementTx &r,bool data=true)const{
  return matchedTxEnd(lease,r,data,false);
 }
 bool lateAggregateReceipt(const ItlP2p::ListenerTimeEvent &lease,const ItlP2p::SharedManagementTx &r)const{
  using Event=ItlP2p::ListenerTimeEvent;
  if(!lease.count || !lease.same(ticket) || lease.physicalStops || r.error!=131 ||
     r.residencyEventScope!=2 || r.residencyCompletion || r.residencyReceiveRequired || r.flushSubmittedNs ||
     !r.reclaimedResponseCurrent(ticket.generation,ticket.dmaEpoch,ticket.serial))return false;
  const auto &e=lease.events[lease.count-1];
  if(!e.uidKnown || e.uid!=r.residencyUid || Event::read(e.add+8)!=9 || e.add[33] ||
     e.starts!=1 || e.failures || e.fragmentFaults || e.unexpectedFragments || e.notificationDropped ||
     e.flushAttempted || e.flushReason || e.flushReceipt.replies || e.flushReceipt.error ||
     !e.startNs || r.submittedNs<e.startNs || r.completedNs<r.submittedNs)return false;
  const uint64_t duration=uint64_t(Event::read(e.add+28))*1024000;
  if(r.submittedNs-e.startNs>=duration)return false;
  // The matched descriptor can be reclaimed after END without a flush, even if
  // END did not observe it pending. A reclaim never grants more radio airtime.
  if(e.phase==Event::Ended && e.ends==1 && r.submittedNs<e.endNs && r.completedNs>=e.endNs)return true;
  return !r.residencyRevoked && r.completedNs-e.startNs>=duration &&
    ((e.phase==Event::Running && !e.ends) || (e.phase==Event::Ended && e.ends==1 && r.completedNs<e.endNs));
 }
 enum class Tail { Unknown, Acked, Retry };
 Tail aggregateTail(const ItlP2p::ListenerTimeEvent &lease,const ItlP2p::SharedManagementTx &r)const{
  // A cumulative SCD advance retires storage; only a per-frame receipt proves delivery.
  if(r.owner.queue!=19 || (!matchedTxEnd(lease,r,true,true) && !lateAggregateReceipt(lease,r)))return Tail::Unknown;
  const bool delivered=(r.baCompletion() || r.prefixRetired)?r.baAcknowledged:
                       (r.status&IWM_TX_STATUS_MSK)==IWM_TX_STATUS_SUCCESS;
  return delivered?Tail::Acked:Tail::Retry;
 }
 bool recorded(const uint8_t *wire,size_t bytes,unsigned kind,const ItlP2p::SharedManagementTx &e,ItlP2p::SharedManagementTx::AckResult ack=ItlP2p::SharedManagementTx::AckResult::None){
  if(!wire||!bytes||bytes>sizeof(records[0].wire))return false;
  if(count==RecordCapacity){
   for(unsigned i=1;i<count;++i)records[i-1]=records[i];
   --count;if(recordsDropped!=UINT32_MAX)++recordsDropped;
  }
  auto &r=records[count++];memset(&r,0,sizeof(r));memcpy(r.wire,wire,bytes);r.bytes=uint32_t(bytes);r.kind=kind;r.channel=radioChannel;
  if(kind==8){r.sparseQuic=claimedTx.sparseQuic;r.offeredNs=claimedTx.at;r.windowNs=startedWindow.hostNs;}
  if((kind==0 || kind==3) && bytes>=40 && wire[0]==0xd0 && e.submittedNs && systemManaged){
   const auto seq=dataLe16(wire+22)>>4;
   auto &snapshot=controlClocks[seq%ControlClockCapacity];
   snapshot.submittedNs=e.submittedNs;snapshot.completedNs=e.completedNs;snapshot.count=0;
   snapshot.sequence=seq;snapshot.status=e.status;snapshot.error=e.error;
   snapshot.gp2=actionRead32(wire+32);snapshot.channel=radioChannel;snapshot.kind=kind;
   snapshot.serviceRevision=preparedServiceRevision;
   snapshot.companionPort=preparedServiceRevision?serviceSnapshot.companionPort:0;
   const auto gp2=snapshot.gp2;
   for(unsigned i=0;i<peers.count;++i){
    const auto &p=peers.peers[i];SharedFollowerWindow w;
    // A newer observation may have arrived during completion; never project it backwards.
    if(!w.resolvePeer(p,gp2,radioChannel,true))continue;
    auto &clock=snapshot.peers[snapshot.count++];memcpy(clock.address,p.address,6);
    clock.slots=w.slots;clock.syncGp2=p.syncReceivedGp2;
    clock.zeroGp2=w.boundary-(w.aw/NativeSyncProfile::presence)*NativeSyncProfile::periodUs;
   }
  }
  r.completionAck=uint8_t(ack);r.status=e.status;r.error=e.error;r.uid=e.residencyUid;r.slot=e.owner.index;r.reclaimed=e.reclaimed;r.inWindow=e.residencyCompletion;r.requestedRate=e.requestedRate;r.responseBytes=e.responseBytes<64?e.responseBytes:64;memcpy(r.response,e.response,r.responseBytes);r.submittedNs=e.submittedNs;r.completedNs=e.completedNs;return true;
 }
};
}
