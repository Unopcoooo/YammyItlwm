namespace ItlIbss { constexpr unsigned kListenerTxLifetimeUs=2000,kListenerBulkLifetimeUs=4000; }
#include "PeerRxBa.hpp"
#include <initializer_list>
#include <memory>
#include <cassert>
#include <cstring>
#include <cstdio>
#include "coexistence-native-abi.hpp"
#include "SharedNativeDiscovery.hpp"
#include "NativeDiscoverySession.hpp"
#include "EngineState.hpp"
ItlAwdl::EngineState ItlAwdl::gEngine{};
#include "fixtures/c46_drained_tail.hpp"
static uint64_t now=1000000000ULL;
static uint64_t itlAwdlRocNowNs(){return now;}
constexpr unsigned IWM_DEVICE_SYSTEM_TIME_REG=0;
struct Replay;
struct {
 Replay *hal=nullptr;bool present=false;unsigned queueId=19;
 struct Pair {unsigned retiredPrefix;}; Pair *pair=nullptr;
 bool ringIdle(unsigned slot)const{return slot==17;}
} owner;
#define itlSharedManagementTx (owner.present?&owner:nullptr)
static bool nativeAwMatches=true;
static bool ItlSharedNativeWindowMatches(uintptr_t,uint16_t,unsigned){return nativeAwMatches;}
static bool ItlSharedNativeVisitMask(uintptr_t,unsigned,uint16_t &mask,uint16_t *idle=nullptr){mask=0xffff;if(idle)*idle=0;return true;}
struct Replay {
 static constexpr unsigned kMicrosecondScale=1000,THREAD_UNINT=0,THREAD_TIMED_OUT=1,THREAD_AWAKENED=2;
 static void clock_interval_to_deadline(unsigned delay,unsigned scale,uint64_t *deadline){*deadline=now+uint64_t(delay)*scale;}
 int commandSleep(void *,uint64_t deadline,unsigned){now=deadline;return THREAD_TIMED_OUT;}
 unsigned creditWakes=0;
 Replay *getMainCommandGate(){return this;}
 void commandWakeup(void *event,bool){assert(event==&awdlNativeDiscovery.waitingPorts);++creditWakes;}
 ItlAwdl::SharedNativeDiscovery awdlSharedNative;
 // Keep the simulated HAL session off the host stack, as in the driver.
 std::unique_ptr<ItlAwdl::NativeDiscoverySession> session=std::make_unique<ItlAwdl::NativeDiscoverySession>();
 ItlAwdl::NativeDiscoverySession &awdlNativeDiscovery=*session;
 struct {struct {uint64_t disabledSerial=0;ItlAwdl::PeerTxBa txBa;unsigned txBaTailBatches=0,tailMs=0,tailFirstSequence=0,tailSubmitted=0,tailMissing=0;}peerLane;ItlP2p::ListenerTimeEvent residency;ItlP2p::SharedManagementTx management;int control=0;}awdlListenerContextTrace;
 bool awdlNativeElectionMetricValid=false;unsigned awdlNativeElectionMetricRequested=0;
 struct {struct {unsigned cur=17,queued=0;}txq[20];}com;
 struct {bool yield=false;} awdlScanPlan;
 Replay *h=this;bool role=true,station=true,idle=true,lock=true,room=true,acquire=true,drain=false;
 uint64_t retireDelay=0,startDelay=0;uint32_t startAgeUs=0;unsigned retires=0,acquires=0,prepared=0,sends=0;
 bool awdlSharedNativeCurrent(bool){return role;}
 unsigned generation(){return 5;}bool awdlSharedNativeRoleReady(){return role;}
 bool stale=false;bool permissionInvalidated(){return stale;}
 bool scanAtEnd=false;unsigned reasons=0;bool macPending=false;unsigned stationReasons(bool *p=nullptr){if(p)*p=macPending;return reasons;}
 bool scanOnRefusal=false;unsigned stationWaits=0;
 bool nativeStationCurrent(uint64_t end){++stationWaits;return (station || (reasons==64 && role)) && now<end;}
 ItlAwdl::ListenerRxCaps listenerRxCaps(unsigned,bool)const{return {};}
 bool listenerHt40(unsigned,bool wide)const{return wide;}
 bool stationCurrent(){return station;}bool queueIdle(){return idle;}bool roomResidency(){return room;}
 bool awdlNativeDiscoveryReady(){return role;}
 uint64_t clockReadDelay=0;
 bool iwm_nic_lock(void*){return lock;}
 void iwm_nic_unlock(void*){if(acquires)now+=clockReadDelay;}
 unsigned iwm_read_prph(void*,unsigned){return 1000+unsigned((now-1000000000ULL)/1000);}
 void awdlSharedNativePublish(){}void awdlNativeDiscoveryPublish(){}
 bool retireResidency(){++retires;if(scanAtEnd)reasons=64;now+=retireDelay;return idle;}
 uint32_t baAnswerDelay=ItlAwdl::SharedNativeDiscovery::NoVisit;
 unsigned baAnswers=0;
 uint32_t peerBaAnswerDelay(uint32_t,uint64_t,uint32_t){return baAnswerDelay;}
 bool servicePeerBa(uint64_t){++baAnswers;baAnswerDelay=ItlAwdl::SharedNativeDiscovery::NoVisit;return true;}
 bool requestedBulk=false;
 bool acquireResidency(unsigned,bool bulk=false){
  const auto &d=awdlNativeDiscovery;
  assert(d.txCount==1 || !d.open || bulk || pendingUmiPeer || baAnswerDelay!=ItlAwdl::SharedNativeDiscovery::NoVisit ||
         (d.txCount==2 && awdlSharedNative.uploadWindowPacket(d.tx[d.txHead],now)));
  requestedBulk=bulk;++acquires;now+=startDelay;if(scanOnRefusal){station=false;reasons=64;}
  if(acquire){auto &v=awdlListenerContextTrace.residency.events[0];v.phase=ItlP2p::ListenerTimeEvent::Running;v.startNs=now;v.startGp2=iwm_read_prph(nullptr,0)-startAgeUs;v.uidKnown=v.starts=1;ItlP2p::ListenerTimeEvent::word(v.add+8,9);ItlP2p::ListenerTimeEvent::word(v.add+28,16);}
  return acquire;}
 bool prepareControl(const uint8_t *frame,size_t,bool captureScheduler,bool singleInShortGrant){assert(!singleInShortGrant || !captureScheduler);assert(captureScheduler==(frame[0]==0xd0));++prepared;owner.present=true;return true;}
 void releaseControl(){owner.present=false;}
 unsigned dataStatus=0x201,preSubmitError=0;
 bool managementTrial(const uint8_t *wire,size_t bytes){++sends;auto &r=awdlListenerContextTrace.management;
  if(preSubmitError){if(wire[0]==0xd0 && preSubmitError!=r.ChannelDenied)reasons=64;r={};r.error=preSubmitError;return false;}
  if(drain){
   auto &e=awdlListenerContextTrace.residency.events[0];r={};
   r.owner.attempted=true;r.owner.phase=ItlAwdl::AuxTxPhase::Completed;r.owner.generation=5;r.owner.queue=2;r.owner.index=47;
   r.dma=6;r.serial=5;r.reclaimed=r.replies=1;r.error=131;r.status=0x8e;r.frameControl=8;r.frameBytes=124;
   r.residencyUid=5893;r.residencyEventScope=2;r.residencyRevoked=1;r.residencyReceiveRequired=0;
   r.submittedNs=now;e.endNs=now+63164;r.flushSubmittedNs=e.endNs+17734;r.completedNs=e.endNs+346045;
   r.responseBytes=sizeof(response);memcpy(r.response,response,sizeof(response));
   e.phase=ItlP2p::ListenerTimeEvent::Ended;e.ends=1;e.endWhilePending=e.flushAttempted=e.flushReason=1;
   e.flushReceipt.queue=0;e.flushReceipt.slot=49;e.flushReceipt.replies=1;e.flushReceipt.bytes=8;memcpy(e.flushReceipt.packet,ack,8);memcpy(e.flush,flush,8);
   if(wire[0]==0xd0){
    // C52 UID 14083 PSF: queue 2 slot 10, END, queue-2 flush ACK, TX response.
    const uint8_t psfResponse[]={48,0,0,32,28,0,10,2,1,0,0,0,13,128,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,10,32,48,128,96,1,243,0,128,40,208,0,142,0,0,0,11,32,0,0};
    r.serial=3;r.frameControl=wire[0];r.frameBytes=bytes;r.owner.index=10;r.residencyUid=e.uid=14083;
    r.submittedNs=369170402068ULL;e.startNs=369170316576ULL;e.endNs=369182241906ULL;
    r.flushSubmittedNs=369182266395ULL;r.completedNs=369182828426ULL;
    memcpy(r.response,psfResponse,sizeof(psfResponse));
    // The firmware echoes the submitted PSF length in this receipt.
    const auto path=ItlAwdl::kControlActionLength+sizeof(ItlAwdl::kLocalHtTlv);
    assert(bytes==path+18+5 && wire[path]==12);
    r.response[38]=uint8_t(bytes);r.response[39]=uint8_t(bytes>>8);
    e.flushReceipt.packet[6]=e.flushReceipt.slot=35;
   }
   now=r.completedNs;return false;
  }
  r.status=dataStatus;r.reclaimed=1;r.error=0;r.residencyUid=awdlListenerContextTrace.residency.uid();r.residencyCompletion=1;r.residencyRevoked=0;r.owner.attempted=true;r.submittedNs=now;return true;
 }

void finishNativeFollower(){}
#include "shared-native-send-methods.inc"
 void retry(bool published){auto &n=awdlSharedNative;auto &d=awdlNativeDiscovery;
  n.lastSubmitted=published;n.retryAfterEnd=published;n.windowMiss=!published;
  for(unsigned turn=0;turn<1;++turn){
   ItlAwdl::NativeDiscoverySession::Packet packet;packet.length=54;packet.at=now-1;packet.bytes[0]=2;uint8_t id=0;const bool sent=false;
#include "shared-native-retry.inc"
  }
 }
 bool ready(){auto &n=awdlSharedNative;auto &d=awdlNativeDiscovery;
  return
#include "shared-native-ready.inc"
  ;
 }
 const uint8_t *pendingUmiPeer=nullptr;
 const uint8_t *nativeUmiPeer(){return pendingUmiPeer;}
 bool waitingForVisit=false,replanned=false;
 bool slot(){
  auto &n=awdlSharedNative;auto &d=awdlNativeDiscovery;auto &e=awdlListenerContextTrace.residency;
  const auto dataTick=now;bool result=false,waitForDataVisit=false,plannedData=false;
  replanned=true;
  for(unsigned turn=0;turn<1;++turn){
#include "shared-native-data-slot.inc"
   replanned=false;
   assert(!waitForDataVisit||((plannedData||wantUmi||wantBaAnswer)&&!slotReady));waitingForVisit=waitForDataVisit;result=slotReady;
  }
  return result;
 }
 void setup(){
  now=1000000000ULL;owner.hal=this;owner.present=false;auto &n=awdlSharedNative;
  const uint8_t local[]={2,0,0,0,0,1};memcpy(n.local,local,6);n.epochHostNs=now;n.epochGp2=1000;n.endNs=now+4000000000ULL;n.ticket.generation=5;n.ticket.role=6;
  assert(n.schedule.arm(5,now,n.endNs,64));
  auto &e=awdlListenerContextTrace.residency;e.count=1;e.ticket=n.ticket;e.ticket.serial=n.ticket.serial=1;e.ticket.dmaEpoch=n.ticket.dmaEpoch=6;
  auto &v=e.events[0];v.phase=ItlP2p::ListenerTimeEvent::Running;v.uidKnown=1;v.uid=9;v.starts=1;v.startNs=now;v.startGp2=1000;ItlP2p::ListenerTimeEvent::word(v.add+8,9);ItlP2p::ListenerTimeEvent::word(v.add+28,16);
 }
};
int main(){
 {Replay r;r.setup();auto &d=r.awdlNativeDiscovery;auto &e=r.awdlListenerContextTrace.residency;
  d.open=true;e.events[0].phase=e.Ended;e.events[0].ends=1;
  r.baAnswerDelay=12000;
  assert(!r.slot() && r.waitingForVisit && !r.acquires && !r.baAnswers);
  r.baAnswerDelay=1000;
  r.slot();
  assert(r.acquires==1 && r.baAnswers==1 && !r.requestedBulk && !d.txCount);
 }
 {Replay r;r.setup();r.awdlScanPlan.yield=true;
  assert(!r.nativeSend(0)&&r.awdlSharedNative.windowMiss&&!r.acquires&&!r.sends);
  r.awdlScanPlan.yield=false;assert(r.nativeSend(0));}
 for(unsigned reasons:{256u,320u,264u,272u}){
  for(bool pending:{false,true}){
   Replay r;r.setup();r.station=false;r.reasons=reasons;r.macPending=pending;
   assert(!r.nativeSend(0) && !r.prepared && !r.sends);
   assert(r.awdlSharedNative.windowMiss==(pending && (reasons==256 || reasons==320)));
   r.station=true;r.reasons=0;assert(r.nativeSend(0));
  }
 }
 for(bool full:{false,true}){
  Replay r;r.setup();r.scanAtEnd=true;r.room=!full;
  assert(!r.nativeSend(0)&&r.awdlSharedNative.windowMiss&&!r.awdlSharedNative.lastSubmitted&&!r.prepared&&!r.acquires);
  r.room=true;r.scanAtEnd=false;r.reasons=0;assert(r.nativeSend(0)&&r.awdlSharedNative.controlCompleted==1);
 }
 {Replay r;r.setup();auto &n=r.awdlSharedNative;
  r.clockReadDelay=2000001;
  assert(!r.nativeSend(0) && n.windowMiss && !n.schedule.submitted && !n.schedule.pending &&
         !n.schedule.stopped && !r.sends && !owner.present);
  r.clockReadDelay=0;
  assert(r.nativeSend(0) && n.controlCompleted==1);
 }
 for(unsigned error:{134u,137u,139u,128u,129u,136u}){
  Replay r;r.setup();auto &n=r.awdlSharedNative;r.preSubmitError=error;
  assert(!r.nativeSend(0));
  if(error==136){assert(n.controlFailed&&n.schedule.stopped);continue;}
  assert(!owner.present&&n.windowMiss&&!n.lastSubmitted&&!n.controlFailed&&!n.schedule.submitted&&!n.schedule.psf);
  r.reasons=r.preSubmitError=0;now=n.schedule.nextMif;assert(r.nativeSend(3)&&n.schedule.completed==1);
 }
 {Replay r;r.setup();r.stale=true;r.preSubmitError=ItlP2p::SharedManagementTx::ChannelDenied;
  assert(!r.nativeSend(0)&&r.awdlSharedNative.windowMiss&&!r.awdlSharedNative.schedule.pending&&!owner.present);
  r.stale=false;r.preSubmitError=0;now=r.awdlSharedNative.schedule.nextMif;assert(r.nativeSend(3));
 }
 for(unsigned reason:{5u,8u}){Replay r;r.setup();r.acquire=false;r.scanOnRefusal=true;
  auto &e=r.awdlListenerContextTrace.residency;auto &v=e.events[0];v.phase=ItlP2p::ListenerTimeEvent::Ended;
  v.uid=15624;v.starts=0;v.startNs=0;v.ends=1;v.failures=2;v.startWaitReason=reason;
  v.addReceipt.slot=142;v.addReceipt.bytes=24;v.addReceipt.replies=1;
  v.notificationCount=2;v.requestedNs=now;v.endNs=now+2;v.startWaitPhase=e.Ended;v.startWaitNs=v.endNs;r.startDelay=3;
  for(unsigned i=0;i<2;++i){
   v.notificationNs[i]=now+1+i;e.word(v.notifications[i]+8,v.uid);
   e.word(v.notifications[i]+12,e.ticket.mac);e.word(v.notifications[i]+16,i+1);
  }
  assert(!r.nativeSend(0)&&r.stationWaits==1&&v.recovered==2&&r.awdlSharedNative.windowMiss&&!r.sends&&!owner.present);
 }
 for(unsigned fault=0;fault<3;++fault){
  Replay r;r.setup();r.acquire=false;
  auto &visit=r.awdlListenerContextTrace.residency.events[0];
  visit.requestedNs=now-(fault==1);visit.startWaitReason=3;visit.startWaitStation=64;
  visit.phase=ItlP2p::ListenerTimeEvent::Ended;visit.ends=1;visit.endWhilePending=fault==2;
  assert(!r.nativeSend(0)&&!r.sends&&!owner.present);
  assert(r.awdlSharedNative.windowMiss==(fault==0));
 }
 {Replay r;r.setup();auto &n=r.awdlSharedNative;auto &e=r.awdlListenerContextTrace.residency;
  now=369170402068ULL;n.epochHostNs=now;n.epochGp2=r.iwm_read_prph(nullptr,0);n.endNs=now+4000000000ULL;
  n.schedule={};assert(n.schedule.arm(5,now,n.endNs,64));n.ticket.serial=e.ticket.serial=3;
  e.events[0].uid=14083;r.drain=true;
  const auto sequence=n.controlSequence;
  assert(!r.nativeSend(0)&&n.lastSubmitted&&n.retryAfterEnd&&!owner.present);
  assert(n.schedule.submitted==1&&!n.schedule.pending&&!n.schedule.stopped&&!n.schedule.completed&&!n.schedule.psf);
  assert(n.controlSequence==sequence+1&&!n.controlCompleted&&!n.controlFailed&&!n.confirmed()&&n.count==1);
  assert(n.schedule.due(5,now,true)==ItlAwdl::BoundedControlSchedule::None);
  r.drain=false;
  now=n.schedule.nextMif;assert(r.nativeSend(3));
  assert(n.schedule.mif==1 && n.schedule.psf==0 && !n.confirmed());
  now=n.schedule.nextPsf;
  if(n.schedule.due(5,now,true)==ItlAwdl::BoundedControlSchedule::Mif)assert(r.nativeSend(3));
  assert(n.schedule.due(5,now,true)==ItlAwdl::BoundedControlSchedule::Psf && r.nativeSend(0));
  assert(n.schedule.submitted==n.schedule.completed+1 && n.controlCompleted==n.schedule.completed && n.schedule.psf==1);
  n.roleAccepted=true;assert(n.confirmed());
 }

 {Replay r;r.setup();auto &n=r.awdlSharedNative;n.endNs=now+1100000000ULL;n.schedule.endNs=n.endNs;r.retireDelay=136382576;
  assert(!r.nativeSend(0)&&n.windowMiss&&!n.lastSubmitted&&!r.prepared&&!r.sends&&r.retires==1);}
 {Replay r;r.setup();auto &n=r.awdlSharedNative;n.endNs=now+1100000000ULL;n.schedule.endNs=n.endNs;r.startDelay=136382576;
  assert(!r.nativeSend(0)&&n.windowMiss&&!n.lastSubmitted&&r.prepared==1&&!r.sends&&!owner.present);}
 {Replay r;r.setup();auto &n=r.awdlSharedNative;
  r.startAgeUs=ItlP2p::ListenerTimeEvent::DurationTu*1024-ItlP2p::ListenerTimeEvent::GuardUs;
  assert(!r.nativeSend(0)&&n.windowMiss&&!n.lastSubmitted&&!n.schedule.pending&&!owner.present);
  assert(!r.sends&&n.controlDeferrals==1);
  r.startAgeUs=0;assert(r.nativeSend(0)&&r.sends==1&&n.controlCompleted==1);}
 {Replay r;r.setup();r.station=false;assert(!r.nativeSend(0)&&!r.awdlSharedNative.windowMiss&&!r.prepared);}
 {Replay r;r.setup();r.idle=false;assert(!r.nativeSend(0)&&!r.awdlSharedNative.windowMiss);}
 {Replay r;r.setup();r.awdlSharedNative.dataPrepared=true;r.awdlSharedNative.frameBytes=80;
  // Missing fresh peer/window proof is temporary, but no second RX wait or event acquisition is permitted after claim.
  assert(!r.nativeSend(8)&&r.awdlSharedNative.windowMiss&&!r.retires&&!r.acquires&&!r.sends&&!owner.present);}
 {Replay r;r.setup();auto &d=r.awdlNativeDiscovery;const uint8_t local[]={2,0,0,0,0,1};
  assert(d.begin(1,1,5,local,now,now+4000000000ULL));d.open=true;d.txCount=1;d.tx[0].at=now;d.tx[0].length=54;
  auto &v=r.awdlListenerContextTrace.residency.events[0];ItlP2p::ListenerTimeEvent::word(v.add+8,4);
  d.waitingPorts=123;
  r.retireDelay=136382576;r.startDelay=5000000;assert(!r.slot()&&r.retires==1&&!r.acquires&&d.txCount==1&&now==1136382576ULL && r.creditWakes==1);
  v.phase=ItlP2p::ListenerTimeEvent::Ended;assert(!r.slot()&&d.txCount==1&&!r.acquires);
 }
 {Replay r;r.setup();auto &n=r.awdlSharedNative;auto &d=r.awdlNativeDiscovery;
  n.bsdOpened=n.roleAccepted=true;n.schedule.psf=n.schedule.mif=1;n.controlCompleted=2;n.dataCompleted=1;d.delivered=1;d.mifService.sent=1;
  n.stopReason=1;assert(r.ready());
  for(unsigned reason=2;reason<=9;++reason){n.stopReason=reason;assert(!r.ready());}
 }
 {Replay r;r.setup();auto &e=r.awdlListenerContextTrace.residency;auto &v=e.events[0];
  v.phase=e.Ended;v.ends=1;v.requestClockKnown=1;v.requestGp2=479263360;v.startGp2=479268548;
  e.word(v.add+16,16);assert(e.lastTxStartDelayUs()==5188);
  v.requestGp2=UINT32_MAX-1000;v.startGp2=v.requestGp2+5188;assert(e.lastTxStartDelayUs()==5188);
  v.endWhilePending=1;assert(!e.lastTxStartDelayUs());v.endWhilePending=0;
  v.startGp2=v.requestGp2+17000;assert(!e.lastTxStartDelayUs());
 }
 // A 53-ms miss must not authorize a 201-ms idle RX across a queued sparse visit.
 for(bool associated:{false,true}){
  Replay r;r.setup();auto &n=r.awdlSharedNative;auto &d=r.awdlNativeDiscovery;
  n.active=true;n.startNs=now;n.modelEpoch=1;
  const uint8_t peer[]={2,0,0,0,0,2};
  for(unsigned age:{0u,40000u}){
   ItlAwdl::SelfControlInput in;memcpy(in.source,peer,6);in.generation=in.currentGeneration=5;
   in.epochGp2=1000;in.nowGp2=1000+age;in.epochHostNs=now;in.nowHostNs=now+uint64_t(age)*1000;in.leaseEndNs=n.endNs;in.subtype=3;
   uint8_t wire[600];size_t size=0;ItlAwdl::SelfControlEvidence ev;
   assert(ItlAwdl::buildSelfControlAdvertisement(in,wire,sizeof(wire),size,ev));
   assert(n.observe(wire,size,1000+age,now+uint64_t(age)*1000));
  }
  auto &p=n.peers.peers[0];for(unsigned i=0;i<p.channels.count;++i)p.channels.entries[i].channel=i==8?6:149;
  using E=ItlP2p::ListenerTimeEvent;
  unsigned age=40000;uint32_t visit=n.NoVisit;
  for(;age<700000;age+=1000){
   const auto clock=1000+age;const auto at=1000000000ULL+uint64_t(age)*1000;
   visit=n.dataVisitDelay(peer,clock,at,E::ReceiveLookaheadUs);
   if(visit>E::DataReceiveLookaheadUs && visit<E::ReceiveDurationTu*1024-ItlAwdl::NativeSyncProfile::periodUs)break;
  }
  assert(age<700000);now=1000000000ULL+uint64_t(age)*1000;
  assert(n.dataVisitDelay(peer,1000+age,now,E::DataReceiveLookaheadUs)==n.NoVisit);
  assert(n.dataVisitDelay(peer,1000+age+visit,now+uint64_t(visit)*1000,0)==0);
  // Even an immediately admitted full RX outlasts this entire common EAW.
  assert(visit+ItlAwdl::NativeSyncProfile::periodUs<E::ReceiveDurationTu*1024);
  assert(n.dataVisitDelay(peer,1000+age+E::ReceiveDurationTu*1024,
   now+uint64_t(E::ReceiveDurationTu)*1024000,E::DataReceiveLookaheadUs)==n.NoVisit);
  assert(d.begin(1,1,5,n.local,now,n.endNs));d.open=true;
  assert(d.learnPeer(p,5,n.modelEpoch,1000+age));d.peers[0].prepared=d.peers[0].published=true;
  memcpy(d.tx[0].bytes,peer,6);d.tx[0].at=now;d.tx[0].length=54;d.txCount=1;
  auto &e=r.awdlListenerContextTrace.residency.events[0];e.phase=E::Ended;e.ends=1;
  n.ticket.homePhy=associated?0:ItlP2p::Invalid;
  assert(!r.slot()&&!r.acquires&&d.txCount==1);
  assert(r.waitingForVisit==!associated);
  assert(n.requestWindow.delayUs==(associated?n.NoVisit:visit));
  if(associated){
   d.txCount=0;d.sharedBsd=true;n.systemManaged=n.preferWideDiscovery=true;n.radioChannel=149;
   auto &flow=n.transferFlows[n.transferFlowIndex];flow.quic=true;flow.bulkRxChannel=149;
   memcpy(flow.peer,peer,6);memcpy(n.transferPeer,peer,6);
   flow.lastBulkRxNs=flow.at=n.transferAtNs=now;
   // A real native OOB request can precede the first BSD packet.
   // The peer's scheduled slot must cause a normal TX grant even with zero BSD queue depth.
   const auto saved=now;
   r.pendingUmiPeer=peer;
   for(unsigned i=0;i<1100 && n.dataVisitDelay(peer,r.iwm_read_prph(nullptr,0),now,0)!=0;++i)now+=1000000;
   assert(n.dataVisitDelay(peer,r.iwm_read_prph(nullptr,0),now,0)==0);
   assert(r.slot() && r.acquires==1 && !n.receiveReservations && !d.txCount);
   r.pendingUmiPeer=nullptr;
   e.phase=E::Ended;e.ends=1;r.acquires=0;now=saved;
   assert(!r.slot() && !r.acquires);
   flow.wideRxBytes=n.BulkTransferBytes;
   for(unsigned i=0;i<100 && !n.bulkTxVisitFits(d,0,r.iwm_read_prph(nullptr,0),now);++i)now+=1000000;
   assert(r.slot() && r.acquires==1 && n.receiveReservations==1 && !r.sends && !d.txCount);

   // An upload can wait for the same opening without spending half its grant outside it.
   now=saved;
   flow.quic=false;flow.lastBulkRxNs=flow.wideRxBytes=0;
   flow.bytes=flow.uploadAckBytes=n.BulkTransferBytes;
   auto &packet=d.tx[0];
   packet.length=1098;packet.at=now;
   auto *eth=packet.bytes;
   eth[12]=0x86;eth[13]=0xdd;eth[14]=0x60;eth[18]=4;eth[19]=20;eth[20]=6;
   eth[54]=0xc0;eth[56]=0x22;eth[57]=0x42;eth[66]=0x50;eth[67]=0x10;
   flow.ports=n.tcpFlow(packet);
   d.tx[1]=packet;d.txCount=2;
   r.awdlListenerContextTrace.residency.ticket=n.ticket;
   e.phase=E::Ended;e.ends=1;r.acquires=0;
   uint32_t delay=n.NoVisit;
   for(unsigned i=0;i<700;++i,now+=1000000){
    const auto clock=r.iwm_read_prph(nullptr,0);
    delay=n.dataVisitDelay(peer,clock,now,16384,nullptr,&packet);
    if(delay>12000 && delay<=16384 && n.bulkTxVisitFits(d,0,clock+delay,now+uint64_t(delay)*1000))break;
   }
   assert(delay>12000 && delay<=16384);
   assert(n.controlBulkVisitFits(d,r.iwm_read_prph(nullptr,0),now,0));
   assert(!r.slot() && r.waitingForVisit && !r.acquires);
   now+=uint64_t(delay)*1000;
   e.phase=E::CancelledBeforeStart;r.acquire=false;
   e.requestedNs=now;E::word(e.add+28,E::BulkTxTu);
   assert(!r.slot() && r.requestedBulk && r.replanned && !n.stopReason && n.bulkStartRefusals==1);
   r.acquire=true;
   assert(r.slot() && !r.requestedBulk && r.acquires==2 && d.txCount==2);
   // Replay a control turn whose prior residency ends near the file opening.
   e.phase=E::Ended;e.ends=1;e.requestClockKnown=true;
   e.startGp2=5000;e.requestGp2=1000;E::word(e.add+16,16);
   n.receiveServiceAtNs=0;d.mifService.sent=1;
   n.schedule.nextPsf=saved+2000000000ULL;
   unsigned shift=0;
   for(now=saved;now<saved+700000000ULL && !shift;now+=512000){
    n.schedule.nextMif=now;
    shift=n.uploadControlDelayUs(d,now+1000000,4000);
   }
   assert(shift);
   now-=512000;r.retireDelay=1000000;
   const auto expected=now+r.retireDelay+uint64_t(shift)*1000;
   assert(!r.nativeSend(ItlAwdl::BoundedControlSchedule::Mif));
   assert(n.windowMiss && n.alignedUploadControls==1 && now==expected && r.acquires==2);

  }
 }
 for(unsigned badQueue=0;badQueue<2;++badQueue){
  Replay r;r.setup();auto &n=r.awdlSharedNative;auto &l=r.awdlListenerContextTrace.residency;auto &d=r.awdlNativeDiscovery;
  n.active=true;n.startNs=now;n.modelEpoch=1;n.ticket.serial=l.ticket.serial=5;
  const uint8_t peer[]={2,0,0,0,0,2};
  for(unsigned age=0;age<=40000;age+=40000){
   ItlAwdl::SelfControlInput in;memcpy(in.source,peer,6);in.generation=in.currentGeneration=5;in.epochGp2=1000;in.nowGp2=1000+age;in.epochHostNs=now;in.nowHostNs=now+uint64_t(age)*1000;in.leaseEndNs=n.endNs;in.subtype=3;
   uint8_t wire[600];size_t size=0;ItlAwdl::SelfControlEvidence ev;assert(ItlAwdl::buildSelfControlAdvertisement(in,wire,sizeof(wire),size,ev));assert(n.observe(wire,size,1000+age,now+uint64_t(age)*1000));
  }
  n.dataPrepared=true;n.frameBytes=124;memcpy(n.frame+4,peer,6);
  unsigned age=41000;for(;age<400000;++age)if(n.dataWindowCurrent(1000+age,1000000000ULL+uint64_t(age)*1000))break;
  assert(age<400000);now=1000000000ULL+uint64_t(age)*1000;
  auto &e=l.events[0];e.uid=5893;e.startNs=now-1000000;e.startGp2=r.iwm_read_prph(nullptr,0)-1000;
  if(!badQueue){
   // Same shape as C48 UID2821: request to actual START took 5188 us.
   const auto epoch=now;assert(d.begin(1,1,5,n.local,now,n.endNs));d.open=true;
   assert(d.learnPeer(n.peers.peers[0],5,n.modelEpoch,r.iwm_read_prph(nullptr,0)));
   d.peers[0].prepared=d.peers[0].published=true;
   memcpy(d.tx[0].bytes,peer,6);d.tx[0].at=now;d.txCount=1;
   // C50 skipped planning for a ready BSD packet immediately after a dedicated END.
   e.phase=ItlP2p::ListenerTimeEvent::Ended;ItlP2p::ListenerTimeEvent::word(e.add+8,9);
   r.acquire=false;e.requestedNs=now;e.startWaitStation=64;e.startWaitReason=3;e.ends=1;
   assert(!r.slot()&&!n.stopReason&&d.txCount==1&&n.slotWaits==1&&!r.sends);
   r.acquire=true;e.ends=0;e.startWaitStation=e.startWaitReason=0;
   r.startDelay=5188000;assert(r.slot()&&d.txCount==1&&r.acquires==2&&n.requestWindow.readyPeer);
   assert(!memcmp(n.requestWindow.destination,peer,6)&&n.requestWindow.delayUs==0);
   now=epoch;r.startDelay=0;e.startGp2=r.iwm_read_prph(nullptr,0)-1000;e.startNs=now-1000000;
  }
  if(!badQueue){
   unsigned starts=0;
   n.radioChannel=6;
   ItlAwdl::gEngine.availabilityWindowContext=&starts;
   ItlAwdl::gEngine.availabilityWindowEvent=[](void *context,bool start,uint32_t,uint16_t,uint32_t channel,bool){
    assert(start&&channel==6&&!owner.present);++*static_cast<unsigned *>(context);
   };
   // Shared AUX records a publication for either transport result; only SUCCESS proves ACK.
   for(unsigned status:{0x201u,0x202u}){
    r.dataStatus=status;n.dataPrepared=true;assert(r.nativeSend(8));
   }
   assert(starts==1&&n.awWindowEvents==1);
   // A managed callback must carry the last on-air clock even with a peer present.
   const uint32_t clock=r.iwm_read_prph(nullptr,0);
   ItlAwdl::SelfControlEvidence proof{};
   proof.availableSlots=0xffff;proof.currentAw=515;proof.nextBoundaryGp2=clock+5000;
   n.systemManaged=true;n.controlAired(proof);
   uint32_t event[3]={};
   ItlAwdl::gEngine.availabilityWindowContext=event;
   ItlAwdl::gEngine.availabilityWindowEvent=[](void *context,bool,uint32_t start,uint16_t aw,uint32_t,bool){
    auto *values=static_cast<uint32_t *>(context);values[0]=start;values[1]=aw;++values[2];
   };
   nativeAwMatches=false;r.publishNativeAwWindow(clock);assert(!event[2]);
   nativeAwMatches=true;r.publishNativeAwWindow(clock);r.publishNativeAwWindow(clock);
   assert(event[0]==proof.nextBoundaryGp2-ItlAwdl::NativeSyncProfile::periodUs && event[1]==512 && event[2]==1);
   n.systemManaged=false;
   ItlAwdl::gEngine.availabilityWindowEvent=nullptr;
   ItlAwdl::gEngine.availabilityWindowContext=nullptr;
   assert(d.submitted==2&&d.peerSubmitted==2&&d.peerCompleted==1);
   assert(uint32_t(d.peerTxResults[0])==0x201&&uint32_t(d.peerTxResults[1])==0x202);
   n.dataPrepared=true;
  }
  if(!badQueue){
   for(unsigned error:{129u,133u,unsigned(ItlP2p::SharedManagementTx::AggregateRateChanged),unsigned(ItlP2p::SharedManagementTx::PeerLaneChanged)}){
    r.preSubmitError=error;n.dataPrepared=true;
    assert(!r.nativeSend(8)&&n.windowMiss&&!n.lastSubmitted&&!d.failed&&!owner.present);
   }
   r.preSubmitError=0;n.dataPrepared=true;
  }
  r.drain=true;r.idle=!badQueue;
  assert(!r.nativeSend(8)&&!owner.present&&n.lastSubmitted);
  assert(d.peerSubmitted==(badQueue?1u:3u) && d.submitted==d.peerSubmitted && d.peerCompleted==(badQueue?0u:1u));
  if(badQueue)assert(!n.retryAfterEnd&&n.dataFailed==1&&d.failed==1);
  else assert(n.retryAfterEnd&&n.drainedData==1&&!n.dataFailed&&!d.failed&&d.submitted==3);
 }
 for(unsigned published=0;published<2;++published){Replay r;r.setup();auto &d=r.awdlNativeDiscovery;const uint8_t local[]={2,0,0,0,0,1};
  assert(d.begin(1,1,5,local,now,now+4000000000ULL));d.open=true;d.wifiSequence=4095;d.awdlSequence=4095;
  r.retry(published);assert(d.txCount==1&&d.tx[d.txHead].softwareRetries==published&&d.tx[d.txHead].at==(published?now:now-1)&&d.tx[d.txHead].bytes[0]==2);
  assert(d.wifiSequence==(published?0:4095)&&d.awdlSequence==(published?0:4095));
 }
 puts("PASS production nativeSend: 136ms RX and START waits cross control horizon without publishing; hard STA/retirement failures remain hard; prepared data does not wait for another ROC");
}
