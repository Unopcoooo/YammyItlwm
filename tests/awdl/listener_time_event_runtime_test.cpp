#include <cassert>
#include <cstring>
#include <cstdio>
#include <initializer_list>
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "coexistence-native-abi.hpp"
#pragma clang diagnostic pop
#include "ListenerContextTrace.hpp"
#include "NativePeerRegistration.hpp"
#include "SharedNativeDiscovery.hpp"
#include "fixtures/c47_qualification_refusal.hpp"
static uint64_t nowNs=1000000000;
static uint64_t itlAwdlRocNowNs(){return nowNs;}
static constexpr unsigned kMillisecondScale=1,THREAD_UNINT=0,THREAD_TIMED_OUT=1,THREAD_AWAKENED=2;
static void clock_interval_to_deadline(unsigned n,unsigned,uint64_t *out){*out=nowNs+uint64_t(n)*1000000;}
static uintptr_t current_thread(){return 123;}
using E=ItlP2p::ListenerTimeEvent;
struct Hal;
struct Gate {Hal *h;unsigned commandSleep(void *,uint64_t,unsigned);};
struct Hal {
 bool prepared=false,prepareFailure=false;unsigned created=0,destroyed=0;uint64_t preparedNs=0;
 bool invalidateWarmupModel=false,modelAfterFirstFragment=false,sourceOnly=false,fragmentCycle=false,advanceOnPrepare=false;uint64_t fragmentAt=0;
 bool controlMode=false,allowMif=false,mifAtLastEnd=false,txSuccess=false,failedEnd=false;unsigned mifAfter=0;unsigned managementCalls=0,removeCalls=0,warmupCalls=0;bool warmupSuccess=true,failFragment=false;uint64_t failedFragmentAt=0;unsigned failStartAfter=0;uint64_t base=nowNs;
 uint32_t gp2(){return controlMode?100000+uint32_t((nowNs-base)/1000):100000;}
 struct Controller {void removeProperty(const char*){}}controller;
 Controller *getController(){return &controller;}
 bool iwm_nic_lock(void*){return true;}void iwm_nic_unlock(void*){}
 uint32_t iwm_read_prph(void*,unsigned){
  auto &e=awdlListenerContextTrace.residency;
  if(prepared && e.count && (E::read(e.events[e.count-1].add+8)==9 || E::read(e.events[e.count-1].add+8)==4) && e.events[e.count-1].phase==E::Running){
   if(expireTx){--expireTx;nowNs+=130000000;if(endMissingAfterExpire)deliverEnd=false;}
   else if(slowTx){--slowTx;nowNs+=3000000;}
  }return gp2();}int com=0;
 struct Rx {bool sampling=false;uint64_t startedNs=0,endedNs=0;unsigned stopReason=0;}awdlListenerRx;
 void awdlListenerContextPublish(){}

 ItlP2p::ListenerContextTrace awdlListenerContextTrace;
 ItlAwdl::SharedNativeDiscovery awdlSharedNative;

 struct Resources {bool valid=true;bool current(const ItlP2p::SharedMacResources::Ticket &,int,unsigned,uint64_t){return valid;}}awdlSharedMacResources;
 struct Station {bool held=true;bool blocks(const ItlP2p::SharedMacResources::Ticket &){return held;}}awdlListenerStation;
 Gate gate{this};Gate *getMainCommandGate(){return &gate;}
 unsigned expireTx=0,slowTx=0,endWithStartTx=0;bool endMissingAfterExpire=false;
 uint64_t dataStartDelay=0;bool dataSuccess=true;unsigned nativeCalls=0,refuseData=0;bool invalidateDataModel=false,invalidateQualificationOnEnd=false,changeDataModel=false;unsigned dataDestination=0;
 bool healthy=true,deliverStart=true,deliverEnd=true,failedStart=false;
 unsigned refuseManagement=0,refusedManagement=0;bool missingRefusalEnd=false,malformedRefusal=false;bool invalidateModelOnTxStart=false;bool revokeOnStart=false;unsigned sleepResult=THREAD_TIMED_OUT;
 uint64_t startAt=0,endAt=0;uint32_t replayEndGp2=0;unsigned calls=0,nextUid=40;
};
unsigned Gate::commandSleep(void *,uint64_t deadline,unsigned){
 nowNs=deadline;auto &e=h->awdlListenerContextTrace.residency;
 uint8_t wire[24]={};E::word(wire+8,e.uid());E::word(wire+12,1);E::word(wire+20,1);
 if(h->startAt && nowNs>=h->startAt && h->deliverStart){
  E::word(wire,h->gp2());E::word(wire+16,E::read(e.events[e.count-1].add+8)==4?0x11:1);const bool refused=E::read(e.events[e.count-1].add+8)==9 && h->refuseManagement;
  if(refused){--h->refuseManagement;++h->refusedManagement;if(h->missingRefusalEnd)h->deliverEnd=false;}
  E::word(wire+20,(refused || h->failedStart || (h->failStartAfter && e.count>h->failStartAfter))?0:1);e.notify(wire,24,6,9,nowNs);h->startAt=0;
  if(refused && h->malformedRefusal)e.events[e.count-1].fragmentFaults=1;
  if(h->revokeOnStart)h->awdlSharedMacResources.valid=false;
  if(h->invalidateWarmupModel && E::read(e.events[e.count-1].add+8)==4 &&
     h->awdlListenerContextTrace.control.deferredFrame!=ItlP2p::Invalid){
   h->invalidateWarmupModel=false;h->modelAfterFirstFragment=true;const uint8_t self[6]={2,0,0,0,0,1};
   assert(h->awdlListenerContextTrace.control.model.reset(self,6));}
  if((h->invalidateModelOnTxStart || (h->invalidateDataModel && h->awdlListenerContextTrace.control.qualificationDue())) && E::read(e.events[e.count-1].add+8)==9){
   h->invalidateDataModel=false;
   h->invalidateModelOnTxStart=false;const uint8_t self[6]={2,0,0,0,0,1};assert(h->awdlListenerContextTrace.control.model.reset(self,6));}
  if(h->endWithStartTx && (E::read(e.events[e.count-1].add+8)==9 || E::read(e.events[e.count-1].add+8)==4)){
   --h->endWithStartTx;nowNs+=E::DurationTu*1024000ULL;E::word(wire,h->gp2());E::word(wire+16,E::read(e.events[e.count-1].add+8)==4?0x22:2);
   e.notify(wire,24,6,9,nowNs);h->endAt=0;}

  if(h->changeDataModel && h->awdlListenerContextTrace.control.qualificationDue() && E::read(e.events[e.count-1].add+8)==9){
   h->changeDataModel=false;ItlAwdl::SelfControlInput in;const uint8_t self[6]={2,0,0,0,0,1},peer[6]={2,0,0,0,0,3};
   auto &c=h->awdlListenerContextTrace.control;assert(c.model.reset(self,6));memcpy(in.source,peer,6);
   in.generation=in.currentGeneration=6;in.epochGp2=in.nowGp2=h->gp2();in.epochHostNs=in.nowHostNs=nowNs;in.leaseEndNs=nowNs+9000000000ULL;in.subtype=3;in.selfMetric=600;
   uint8_t frame[ItlAwdl::kLinkIdentityLength];size_t size=0;assert(ItlAwdl::buildLinkIdentity(in,frame,sizeof(frame),size));assert(c.observe(frame,size,6,9,h->gp2(),nowNs));
  }
 }else if(h->failedFragmentAt && nowNs>=h->failedFragmentAt){
  E::word(wire,h->gp2());E::word(wire+16,0x20);E::word(wire+20,0);assert(e.notify(wire,24,6,9,nowNs));h->failedFragmentAt=0;
 }else if(h->fragmentAt && nowNs>=h->fragmentAt){
  E::word(wire,h->gp2());E::word(wire+16,0x20);assert(e.notify(wire,24,6,9,nowNs));
  E::word(wire+16,0x10);assert(e.notify(wire,24,6,9,nowNs));h->fragmentAt=0;
 }else if(h->endAt && nowNs>=h->endAt && h->deliverEnd){
  if(h->replayEndGp2)E::word(wire+4,1284);
  E::word(wire,h->replayEndGp2?h->replayEndGp2:(h->controlMode?h->gp2():116384));E::word(wire+16,E::read(e.events[e.count-1].add+8)==4?0x22:2);E::word(wire+20,(h->failedEnd || h->failFragment)?0:1);e.notify(wire,24,6,9,nowNs);h->endAt=0;
 }
 if(h->invalidateQualificationOnEnd && h->awdlListenerContextTrace.control.qualificationDue() && e.count && e.events[e.count-1].phase==E::Ended){
  h->invalidateQualificationOnEnd=false;const uint8_t self[6]={2,0,0,0,0,1};assert(h->awdlListenerContextTrace.control.model.reset(self,6));
 }
 if(h->controlMode && h->allowMif && (!h->modelAfterFirstFragment || e.events[e.count-1].fragmentSerial>=2) && h->awdlListenerContextTrace.control.active && nowNs<h->awdlListenerContextTrace.control.endNs && e.count+e.historyDropped>h->mifAfter && E::read(e.events[e.count-1].add+8)==4 &&
    (h->mifAtLastEnd?(e.count==E::ReceiveBudget && e.events[e.count-1].phase==E::Ended):e.events[e.count-1].phase==E::Running)){
  ItlAwdl::SelfControlInput in;const uint8_t peer[6]={2,0,0,0,0,2};memcpy(in.source,peer,6);
  in.generation=in.currentGeneration=6;in.epochGp2=in.nowGp2=h->gp2();in.epochHostNs=in.nowHostNs=nowNs;
  in.leaseEndNs=nowNs+9000000000ULL;in.subtype=3;in.selfMetric=600;
  uint8_t advert[ItlAwdl::kLinkIdentityLength];size_t n=0;assert(ItlAwdl::buildLinkIdentity(in,advert,sizeof(advert),n));
  assert(h->awdlListenerContextTrace.control.observe(advert,n,6,9,h->gp2(),nowNs));
  if(!h->sourceOnly)e.noteReceive(h->awdlListenerContextTrace.state.ticket,h->gp2(),nowNs);
 }
 return h->sleepResult;
}
static constexpr unsigned IWM_DEVICE_SYSTEM_TIME_REG=0;
struct FakeTx {
 bool native149=false,singleInShortGrant=false;Hal *hal=nullptr;unsigned calls=0;void *held=nullptr;ItlP2p::SharedManagementTx evidence;
 explicit FakeTx(Hal *h):hal(h){++h->created;}
 ~FakeTx(){++hal->destroyed;hal->prepared=false;}
 void schedulerSnapshot(unsigned phase){assert(phase==0 && !evidence.owner.pending);const auto &e=hal->awdlListenerContextTrace.residency;assert(!e.count || e.events[e.count-1].phase==E::Ended || (E::read(e.events[e.count-1].add+8)==4 && e.events[e.count-1].fragmentOpen));}
 bool prepareControl(const ItlP2p::SharedMacResources::Ticket&,const uint8_t*,unsigned,const uint8_t*,size_t){
  assert(!singleInShortGrant);
  nowNs+=5000000;hal->prepared=true;hal->preparedNs=nowNs;held=this;
  if(hal->advanceOnPrepare && hal->awdlListenerContextTrace.residency.events[hal->awdlListenerContextTrace.residency.count-1].phase==E::Running){hal->advanceOnPrepare=false;auto &l=hal->awdlListenerContextTrace.residency;
   uint8_t n[24]={};E::word(n,hal->gp2());E::word(n+8,l.uid());E::word(n+12,1);E::word(n+20,1);
   E::word(n+16,0x20);assert(l.notify(n,24,6,9,nowNs));E::word(n+16,0x10);assert(l.notify(n,24,6,9,nowNs));
   assert(l.noteReceive(hal->awdlListenerContextTrace.state.ticket,hal->gp2(),nowNs));
  }
  return !hal->prepareFailure;}
 void publish(){}
};
using ItlSharedManagementTx=FakeTx;
static FakeTx *itlSharedManagementTx=nullptr;
template<class T>static bool ItlSharedNativeControlBusy(T*){return false;}
struct Runtime {
 Hal *h;unsigned action=10;
 unsigned targetChannel=6;bool initialWide=false,probe149=false,native149=false;
 bool nativeTrial(){++h->nativeCalls;return true;}
 struct Endpoint {bool ready=true;bool current(){return ready;}}endpoint{};
#include "listener-data-trial-method.inc"
 bool address(uint8_t out[6]){memset(out,0,6);out[0]=2;out[5]=1;return true;}
 ItlAwdl::ListenerRxCaps listenerRxCaps(unsigned,bool)const{return {};}
 bool listenerHt40(unsigned,bool wide)const{return wide;}
 bool activeTransmitAllowed(){return true;}
#include "listener-prepared-control-methods.inc"
 bool managementTrial(const uint8_t *wire,size_t bytes){
  const bool warming=action==11 && h->awdlListenerContextTrace.action!=12 && bytes==40;
  if(warming){
   ++h->warmupCalls;auto &c=h->awdlListenerContextTrace.control;auto &l=h->awdlListenerContextTrace.residency;
   assert(!c.count && c.warmup.bytes==40 && !c.schedule.pending);
   assert(l.events[l.count-1].fragmentSerial==1 && c.deferredUid!=l.uid());
   auto &m=h->awdlListenerContextTrace.management;m={};m.frameBytes=40;m.residencyReceiveRequired=0;m.residencyEventScope=1;
   m.owner.generation=6;m.dma=9;m.residencyUid=l.uid();m.residencyFragment=l.events[l.count-1].fragmentSerial;
   m.submittedNs=nowNs;nowNs+=36000000;m.completedNs=nowNs;m.reclaimed=1;m.status=h->warmupSuccess?1:142;
   m.residencyCompletion=h->warmupSuccess && l.completionInWindow(nowNs,false);m.error=m.residencyCompletion?0:131;
   return m.residencyCompletion;
  }
  if(wire[0]==8)h->dataDestination=wire[9];
  ++h->managementCalls;
  auto &e=h->awdlListenerContextTrace.residency;assert(E::read(e.events[e.count-1].add+8)==(h->awdlListenerContextTrace.action==12?4u:9u));
  assert(e.mayTransmit(h->awdlListenerContextTrace.state.ticket,h->gp2(),h->awdlListenerContextTrace.action==12));
  if(h->awdlListenerContextTrace.action==12){assert(bytes==40 && e.events[e.count-1].admissionStage==6);}
  else {assert(h->prepared && h->preparedNs<=e.events[e.count-1].requestedNs);
   if(action==11){const auto &c=h->awdlListenerContextTrace.control;
    assert(c.warmupDone && h->warmupCalls==1 && nowNs>=c.warmup.completedNs);
    if(wire[0]==0xd0)assert(ItlAwdl::actionRead32(wire+32)==h->gp2());
    else assert((h->awdlListenerContextTrace.action==13 || h->awdlListenerContextTrace.action==14) && ItlAwdl::dataPlainFrameValid(wire,bytes));
    assert(!e.events[e.count-1].fragmentSerial && !e.events[e.count-1].add[33]);}
  }
  if(!h->txSuccess || (wire[0]==8 && !h->dataSuccess))return false;
  auto &m=h->awdlListenerContextTrace.management;m={};m.frameBytes=uint16_t(bytes);m.frameControl=wire[0];
  m.residencyEventScope=action==11 && h->awdlListenerContextTrace.action!=12?2:0;m.residencyUid=e.uid();m.residencyFragment=e.events[e.count-1].fragmentSerial;m.residencyReceiveRequired=h->awdlListenerContextTrace.action==12;
  m.owner.generation=6;m.dma=9;m.reclaimed=1;m.status=1;m.submittedNs=nowNs;
  nowNs+=1000000;m.completedNs=nowNs;return e.completionInWindow(nowNs,m.residencyReceiveRequired);}
#include "listener-control-loop-method.inc"
 unsigned generation(){return 6;}uint64_t dmaEpoch(){return 9;}int ledger(){return 0;}
 uint64_t pendingUntil=0;
 unsigned unhealthyReasons=64;
 unsigned stationReasons(bool *pending=nullptr){
  if(pending)*pending=nowNs<pendingUntil;
  return h->healthy?(nowNs<pendingUntil?256:0):unhealthyReasons;
 }
 bool stationCurrent(){return h->healthy;}
 bool txIdle=true;bool queueIdle(){return txIdle;}
 bool sendResidency(bool remove){
  auto &e=h->awdlListenerContextTrace.residency;uint8_t raw[24]={};++h->calls;
  if(!remove && E::read(e.events[e.count-1].add+8)==9 && h->awdlListenerContextTrace.control.qualificationDue() && h->refuseData){--h->refuseData;++h->refuseManagement;}
  const auto uid=remove?e.uid():++h->nextUid;E::word(raw,20);raw[4]=0x29;raw[6]=3;raw[7]=9;
  E::word(raw+8,1);E::word(raw+12,E::read(e.events[e.count-1].add+8));E::word(raw+16,uid);E::word(raw+20,1);
  e.beginCommand(0x29,9,3);e.reply(0x29,9,3,6,9,raw,24);
  bool result=e.finish(0,reinterpret_cast<iwm_rx_packet*>(raw),24,6,9);
  if(remove){++h->removeCalls;h->startAt=0;h->endAt=nowNs+3000000;}
  else {h->startAt=nowNs+(h->awdlListenerContextTrace.control.qualificationDue() && h->dataStartDelay?h->dataStartDelay:2000000);h->endAt=h->startAt+E::read(e.events[e.count-1].add+28)*1024000ULL;
   h->fragmentAt=h->fragmentCycle && E::read(e.events[e.count-1].add+8)==4?nowNs+30000000:0;
   h->failedFragmentAt=h->failFragment && E::read(e.events[e.count-1].add+8)==4?nowNs+50000000:0;}
  return result;
 }
#include "listener-time-event-runtime-methods.inc"
#include "listener-no-data-method.inc"
};
static void prepare(Hal &h){
 auto &t=h.awdlListenerContextTrace.state.ticket;t.serial=1;t.generation=6;t.dmaEpoch=9;t.mac=1;t.phy=1;t.role=2;t.separate=true;
 h.awdlListenerContextTrace.state.admissionClosed=true;assert(h.awdlListenerContextTrace.residency.reset(t));
}
static void replayC51ShortReceive(){
 // Actual UID 4100 reply and notifications from C51 epoch 1.
 Hal h;prepare(h);auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;
 auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;
 Runtime r{&h};r.action=11;
 const uint64_t requested=462329127283ULL;
 const uint32_t gp2=446383878;
 const uint8_t reply[]={20,0,0,56,41,0,17,0,0,0,0,0,4,0,0,0,4,16,0,0,1,0,0,0};
 uint8_t wire[24]={};E::word(wire+4,1284);E::word(wire+8,4100);E::word(wire+12,1);
 assert(e.beginAdd(t,123,requested,true,&gp2,true));e.beginCommand(0x29,0,17);e.reply(0x29,0,17,6,9,reply,24);
 assert(e.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),24,6,9));
 auto irq=[&](uint32_t clock,unsigned action,unsigned status,uint64_t ns){
  E::word(wire,clock);E::word(wire+16,action);E::word(wire+20,status);assert(e.notify(wire,24,6,9,ns));
 };
 irq(446403759,1,0,462349060981ULL);irq(446403767,16,1,462349077181ULL);
 nowNs=462349091356ULL;assert(!r.waitResidency(true) && e.events[0].startWaitReason==5);
 assert(!e.mayTransmit(t,446403768,false) && !e.eventSubmissionCurrent(4100,1));
 assert(!r.recoverShortReceiveRefusal(requested) && e.blocked() && !h.removeCalls);
 // Replay the same wait with the captured END delivered during commandSleep.
 nowNs=462349091356ULL;h.endAt=462367145957ULL;h.replayEndGp2=446417094;
 r.txIdle=false;assert(!r.recoverShortReceiveRefusal(requested) && e.retiredShortReceiveRefusal());
 r.txIdle=true;h.replayEndGp2=0;
 auto &old=e.events[0];old.notificationDropped=1;assert(!r.recoverShortReceiveRefusal(requested));old.notificationDropped=0;
 ++old.notifications[2][8];assert(!e.retiredShortReceiveRefusal());--old.notifications[2][8];
 FakeTx pending(&h);itlSharedManagementTx=&pending;assert(!r.recoverShortReceiveRefusal(requested));itlSharedManagementTx=nullptr;
 h.awdlSharedMacResources.valid=false;assert(!r.recoverShortReceiveRefusal(requested));h.awdlSharedMacResources.valid=true;
 old.startWaitReason=3;old.startWaitStation=8;
 h.healthy=false;assert(!r.recoverShortReceiveRefusal(requested));h.healthy=true;
 assert(r.recoverShortReceiveRefusal(requested) && old.recovered==3);
 old.recovered=0;old.startWaitReason=5;old.startWaitStation=0;
 assert(!r.recoverShortReceiveRefusal(requested+1));assert(r.recoverShortReceiveRefusal(requested));
 assert(old.recovered==3 && !r.recoverShortReceiveRefusal(requested) && !e.mayTransmit(t,446417095,false));
 h.controlMode=true;h.base=nowNs-uint64_t(446417100-100000)*1000;
 assert(r.acquireReceiveResidency(true) && e.count==2 && e.uid()!=4100 && e.events[1].starts==1);
 assert(r.retireResidency());
}
static void replaySplitShortReceiveRefusal(){
 Hal h;prepare(h);auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;
 auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;
 Runtime r{&h};r.action=11;r.native149=true;
 const uint64_t requested=1755473301301ULL;
 const uint32_t gp2=644304028;
 const uint8_t reply[]={20,0,0,56,41,0,221,0,0,0,0,0,4,0,0,0,222,1,0,0,1,0,0,0};
 assert(e.beginAdd(t,123,requested,true,&gp2,true));
 e.beginCommand(0x29,0,221);e.reply(0x29,0,221,6,9,reply,24);
 assert(e.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),24,6,9));
 uint8_t wire[24]={};E::word(wire+8,478);E::word(wire+12,1);
 auto irq=[&](uint32_t clock,unsigned action,unsigned status,uint64_t ns){
  E::word(wire,clock);E::word(wire+16,action);E::word(wire+20,status);assert(e.notify(wire,24,6,9,ns));
 };
 irq(644321517,1,0,1755490860226ULL);irq(644321525,16,1,1755490869507ULL);
 nowNs=1755490884489ULL;assert(!r.waitResidency(true) && e.events[0].startWaitReason==5);
 irq(644324969,32,1,1755494340155ULL);
 assert(!e.retiredShortReceiveRefusal() && e.blocked());
 nowNs=1755507689003ULL;irq(644338202,2,0,nowNs);
 auto &event=e.events[0];
 assert(e.retiredShortReceiveRefusal() && !e.mayTransmit(t,644338203,false));
 event.notifications[2][8]^=1;assert(!r.recoverShortReceiveRefusal(requested));event.notifications[2][8]^=1;
 event.notifications[3][20]=1;assert(!r.recoverShortReceiveRefusal(requested));event.notifications[3][20]=0;
 h.healthy=false;r.unhealthyReasons=64|8;
 assert(!r.recoverShortReceiveRefusal(requested));
 r.unhealthyReasons=64;
 assert(r.recoverShortReceiveRefusal(requested) && event.recovered==3);
 assert(!r.acquireReceiveResidency(true) && e.count==1);
 h.healthy=true;h.controlMode=true;h.base=nowNs-uint64_t(644338220-100000)*1000;
 assert(r.acquireReceiveResidency(true) && e.uid()!=478);
 assert(r.retireResidency());
}
static void replayC65WholeRefusal(unsigned endAction,bool scan=false,bool detachedLong=false){
 Hal h;prepare(h);auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;if(detachedLong){t.separate=true;t.homePhy=ItlP2p::Invalid;}
 auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;
 Runtime r{&h};r.action=11;
 const uint64_t requested=313604151331ULL;const uint32_t gp2=292433223;
 const uint8_t reply[]={20,0,0,56,41,0,63,0,0,0,0,0,4,0,0,0,45,16,0,0,1,0,0,0};
 assert(e.beginAdd(t,123,requested,true,&gp2,!detachedLong));e.beginCommand(0x29,0,63);e.reply(0x29,0,63,6,9,reply,24);
 assert(e.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),24,6,9));
 uint8_t wire[24]={};E::word(wire+4,0x1705);E::word(wire+8,4141);E::word(wire+12,1);
 E::word(wire,0x116e2ff1);E::word(wire+16,1);assert(e.notify(wire,24,6,9,313604860573ULL));
 nowNs=313604876206ULL;assert(!r.waitResidency(true)&&!e.retiredShortReceiveRefusal());
 E::word(wire,292464159);E::word(wire+16,endAction);nowNs=313635171914ULL;assert(e.notify(wire,24,6,9,nowNs));
 auto &last=e.events[0];last.notifications[1][8]^=1;assert(!e.retiredShortReceiveRefusal());last.notifications[1][8]^=1;
 if(detachedLong)assert(!e.retiredShortReceiveRefusal());
 if(scan){last.startWaitReason=3;last.startWaitStation=64;}
 assert(r.recoverShortReceiveRefusal(requested)&&last.recovered==3&&!e.mayTransmit(t,292464160,false));
 h.controlMode=true;h.base=nowNs-uint64_t(292464160-100000)*1000;
 assert(r.acquireReceiveResidency(true)&&e.count==2&&e.uid()!=4141&&e.events[1].starts==1);
 assert(r.retireResidency());
}
static void replayDetachedScanRefusal(bool shortWindow){
 Hal h;prepare(h);auto &t=h.awdlListenerContextTrace.state.ticket;
 t.role=6;t.separate=true;t.homePhy=ItlP2p::Invalid;
 auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;
 Runtime r{&h};r.action=11;
 const uint64_t requested=492971812062ULL;const uint32_t gp2=240247314;
 const uint8_t reply[]={20,0,0,56,41,0,17,0,0,0,0,0,4,0,0,0,88,33,0,0,1,0,0,0};
 assert(e.beginAdd(t,123,requested,true,&gp2,shortWindow));e.beginCommand(0x29,0,17);e.reply(0x29,0,17,6,9,reply,24);
 assert(e.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),24,6,9));
 uint8_t wire[24]={};E::word(wire+8,8536);E::word(wire+12,1);
 auto &last=e.events[0];last.startWaitReason=3;last.startWaitStation=64;
 auto irq=[&](unsigned clock,unsigned action,unsigned status,uint64_t ns){
  E::word(wire,clock);E::word(wire+16,action);E::word(wire+20,status);assert(e.notify(wire,24,6,9,ns));
 };
 irq(0xe53f9b4,1,0,493109329881ULL);irq(0xe53f9bd,16,1,493109331770ULL);
 irq(0xe53fbbd,32,0,493109490930ULL);assert(!e.retiredShortReceiveRefusal());
 irq(0xe561806,2,0,493247898026ULL);
 assert(r.recoverShortReceiveRefusal(requested) && last.recovered==3 && !e.mayTransmit(t,0xe561807,false));
 last.notifications[2][8]^=1;assert(!e.retiredDetachedReceive());
}
static void replayScanReceive(bool combined,bool interrupted=false,bool shortWindow=true){
 Hal h;prepare(h);auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;
 auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;
 Runtime r{&h};r.action=11;
 if(interrupted){t.separate=true;t.homePhy=ItlP2p::Invalid;assert(e.reset(t));e.nativeData=true;}
 const uint64_t requested=420535999137ULL;const uint32_t gp2=0x18059000;
 const uint8_t reply[]={20,0,0,56,41,0,150,0,0,0,0,0,4,0,0,0,22,28,0,0,1,0,0,0};
 assert(e.beginAdd(t,123,requested,true,&gp2,shortWindow));e.beginCommand(0x29,0,150);e.reply(0x29,0,150,6,9,reply,24);
 assert(e.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),24,6,9));
 uint8_t wire[24]={};E::word(wire+8,0x1c16);E::word(wire+12,1);
 auto irq=[&](unsigned clock,unsigned action,unsigned status,uint64_t ns){
  E::word(wire,clock);E::word(wire+16,action);E::word(wire+20,status);assert(e.notify(wire,24,6,9,ns));
 };
 irq(0x1805a660,0x11,1,420541465792ULL);
 assert(!e.retiredScanReceive());
 if(combined){
  irq(0x1805e436,0x22,1,420557244371ULL);
 }else{
  irq(0x1805c558,0x20,interrupted?0:1,420549346539ULL);
  assert(!e.retiredScanReceive());irq(0x18060559,2,0,420565778499ULL);
 }
 auto &v=e.events[0];v.startWaitReason=3;v.startWaitStation=64;
 nowNs=v.endNs;v.notificationDropped=1;assert(!r.recoverShortReceiveRefusal(requested));
 v.notificationDropped=0;assert(r.recoverShortReceiveRefusal(requested)&&v.recovered==4);
 assert(!r.recoverShortReceiveRefusal(requested)&&!e.mayTransmit(t,v.endGp2,false));
}
// Whole-event and fragment notifications may be coalesced. Scheduling status
// affects admission, but the matching whole END still finishes the allocation.
static void replayC111EndedShortReceive(){
 Hal h;prepare(h);auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;
 auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;
 Runtime r{&h};r.action=11;
 const uint64_t requested=1118471735857ULL;
 const uint32_t gp2=1101106863;
 const uint8_t reply[]={20,0,0,56,41,0,17,0,0,0,0,0,4,0,0,0,136,7,0,0,1,0,0,0};
 assert(e.beginAdd(t,123,requested,true,&gp2,true));e.beginCommand(0x29,0,17);
 e.reply(0x29,0,17,6,9,reply,24);
 assert(e.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),24,6,9));
 const uint8_t start[]={0x67,0xb4,0xa1,0x41,0xde,0x31,1,0,0x88,7,0,0,1,0,0,0,0x11,0,0,0,1,0,0,0};
 const uint8_t end[]={0x69,0xd0,0xa1,0x41,0xde,0x31,1,0,0x88,7,0,0,1,0,0,0,0x22,0,0,0,1,0,0,0};
 assert(e.notify(start,24,6,9,1118481443046ULL));
 assert(!r.recoverShortReceiveRefusal(requested));
 assert(e.notify(end,24,6,9,1118488640663ULL));
 nowNs=1118491346829ULL;assert(!r.waitResidency(true));
 auto &v=e.events[0];assert(v.startWaitReason==8);
 assert(!r.recoverShortReceiveRefusal(requested+1));
 r.txIdle=false;assert(!r.recoverShortReceiveRefusal(requested));r.txIdle=true;
 v.notifications[1][8]^=1;assert(!r.recoverShortReceiveRefusal(requested));v.notifications[1][8]^=1;
 assert(r.recoverShortReceiveRefusal(requested)&&v.recovered==4);
 assert(!r.recoverShortReceiveRefusal(requested)&&!e.mayTransmit(t,v.endGp2,false));
}
static void detachedRetirementMatrix(){
 const unsigned layouts[][6]={{1,2},{0x11,0x22},{1,16,0x22},{0x11,32,2},
                               {1,16,32,2},{0x11,32,16,32,2},{1,16,32,16,32,2},{0x11,32,16,0x22},
                               {1,16,32,16,0x22}};
 for(const auto &layout:layouts){
  unsigned n=0;while(n<6 && layout[n])++n;
  for(bool shortWindow:{false,true})for(unsigned mask=0;mask<(1u<<n);++mask){
   Hal h;prepare(h);auto &t=h.awdlListenerContextTrace.state.ticket;
   t.role=6;t.separate=true;t.homePhy=ItlP2p::Invalid;
   auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;
   const uint32_t gp2=500;
   const uint8_t reply[]={20,0,0,56,41,0,17,0,0,0,0,0,4,0,0,0,88,33,0,0,1,0,0,0};
   assert(e.beginAdd(t,123,1000,true,&gp2,shortWindow));
   e.beginCommand(0x29,0,17);e.reply(0x29,0,17,6,9,reply,24);
   assert(e.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),24,6,9));
   auto &v=e.events[0];v.startWaitReason=3;v.startWaitStation=64;
   uint8_t wire[24]={};E::word(wire+8,8536);E::word(wire+12,t.mac);
   for(unsigned j=0;j<n;++j){
    assert(!e.retiredDetachedReceive());E::word(wire,gp2+j+1);E::word(wire+16,layout[j]);
    E::word(wire+20,(mask>>j)&1);assert(e.notify(wire,24,6,9,1001+j));
   }
   assert(e.retiredDetachedReceive() && !e.mayTransmit(t,gp2+n+1,false));
   v.endWhilePending=1;assert(!e.retiredDetachedReceive());v.endWhilePending=0;
   v.notifications[n-1][8]^=1;assert(!e.retiredDetachedReceive());v.notifications[n-1][8]^=1;
   v.notifications[n-1][20]=2;assert(!e.retiredDetachedReceive());
  }
 }
}
static void replayC114EndedBeforeControlStart(){
 E e;ItlP2p::SharedMacResources::Ticket t;
 t.serial=10;t.generation=5;t.dmaEpoch=6;t.mac=t.phy=1;t.role=6;t.separate=true;
 const uint8_t add[]={0x01,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x09,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x10,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x10,0x00,0x00,0x00,0x01,0x00,0x03,0x08};
 const uint8_t reply[]={0x14,0x00,0x00,0x38,0x29,0x00,0x28,0x00,0x00,0x00,0x00,0x00,0x09,0x00,0x00,0x00,0x22,0x01,0x00,0x00,0x01,0x00,0x00,0x00};
 const uint8_t start[]={0xdf,0x85,0x5e,0x54,0x75,0xc4,0x05,0x00,0x22,0x01,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x00,0x00,0x00};
 const uint8_t end[]={0xe5,0x85,0x5e,0x54,0x75,0xc4,0x05,0x00,0x22,0x01,0x00,0x00,0x01,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x01,0x00,0x00,0x00};

 const uint64_t request=5730313536160ULL,startNs=5730330394223ULL,endNs=5730330400718ULL;
 assert(e.reset(t));e.nativeData=true;
 const uint32_t gp2=1415463971;assert(e.beginAdd(t,123,request,false,&gp2));
 assert(!memcmp(e.events[0].add,add,sizeof(add)));
 e.beginCommand(0x29,0,40);e.reply(0x29,0,40,5,6,reply,sizeof(reply));
 assert(e.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),sizeof(reply),5,6));
 assert(e.notify(start,sizeof(start),5,6,startNs));
 assert(!e.retiredLateTx(request));
 assert(e.notify(end,sizeof(end),5,6,endNs));
 auto &x=e.events[0];x.startWaitReason=8;x.startWaitPhase=E::Ended;x.startWaitNs=5730330408285ULL;
 assert(e.retiredLateTx(request));assert(!e.retiredLateTx(request+1));
 x.endWhilePending=true;assert(!e.retiredLateTx(request));x.endWhilePending=false;
 x.notifications[1][8]^=1;assert(!e.retiredLateTx(request));x.notifications[1][8]^=1;
 x.startWaitNs=endNs-1;assert(!e.retiredLateTx(request));x.startWaitNs=endNs;
 x.recovered=5;assert(!e.retiredLateTx(request));
}
static void replay149LongRefusal(){
 Hal h;prepare(h);auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;
 auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;
 Runtime r{&h};r.action=11;r.native149=true;
 const uint32_t gp2=2927397662;const uint64_t requested=3245780137510ULL;
 const uint8_t reply[]={20,0,0,56,41,0,28,0,0,0,0,0,4,0,0,0,159,49,0,0,1,0,0,0};
 assert(e.beginAdd(t,123,requested,true,&gp2,false));e.beginCommand(0x29,0,28);e.reply(0x29,0,28,6,9,reply,24);
 assert(e.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),24,6,9));
 const uint32_t clocks[]={2927470009u,2927470017u,2927524059u,2927533734u,2927594330u};
 const uint32_t actions[]={1,16,32,16,34};
 uint8_t wire[24]={};E::word(wire+8,12703);E::word(wire+12,t.mac);
 auto notify=[&](unsigned i){
  E::word(wire,clocks[i]);E::word(wire+16,actions[i]);E::word(wire+20,i?1:0);
  nowNs=requested+uint64_t(clocks[i]-gp2)*1000;assert(e.notify(wire,24,6,9,nowNs));
 };
 notify(0);notify(1);
 assert(!r.waitResidency(true)&&!e.retiredTwoFragmentRefusal(E::ReceiveDurationTu));
 for(unsigned i=2;i<5;++i)notify(i);
 auto &v=e.events[0];assert(e.retiredTwoFragmentRefusal(E::ReceiveDurationTu) && !e.mayTransmit(t,clocks[4],false));
 ++v.notifications[3][8];assert(!e.retiredTwoFragmentRefusal(E::ReceiveDurationTu));--v.notifications[3][8];
 r.native149=false;assert(!r.recoverShortReceiveRefusal(requested));r.native149=true;
 r.txIdle=false;assert(!r.recoverShortReceiveRefusal(requested));r.txIdle=true;
 assert(r.recoverShortReceiveRefusal(requested)&&v.recovered==3);
 h.controlMode=true;h.base=nowNs-uint64_t(clocks[4]-100000)*1000;
 assert(r.acquireReceiveResidency(false) && e.count==2 && e.uid()!=12703 && e.events[1].starts==1);
 assert(r.retireResidency());
}

static void replayC125zvShortRefusal(){
 Hal h;prepare(h);auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;
 auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;
 Runtime r{&h};r.action=11;r.native149=true;
 const uint32_t gp2=187020912;const uint64_t requested=255889580037ULL;
 // Reconstruct the ADD reply for UID 5219, then replay the five captured notifications.
 const uint8_t reply[]={20,0,0,56,41,0,28,0,0,0,0,0,4,0,0,0,99,20,0,0,1,0,0,0};
 assert(e.beginAdd(t,123,requested,true,&gp2,true));e.beginCommand(0x29,0,28);e.reply(0x29,0,28,6,9,reply,24);
 assert(e.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),24,6,9));
 const uint8_t notifications[][24]={{201,252,37,11,64,49,0,0,99,20,0,0,1,0,0,0,1,0,0,0,0,0,0,0},
  {210,252,37,11,64,49,0,0,99,20,0,0,1,0,0,0,16,0,0,0,1,0,0,0},
  {24,10,38,11,64,49,0,0,99,20,0,0,1,0,0,0,32,0,0,0,1,0,0,0},
  {34,51,38,11,66,49,0,0,99,20,0,0,1,0,0,0,16,0,0,0,1,0,0,0},
  {81,55,38,11,66,49,0,0,99,20,0,0,1,0,0,0,34,0,0,0,1,0,0,0}};
 const uint64_t times[]={255907674095ULL,255907685304ULL,255911043192ULL,255921558642ULL,255922665824ULL};
 for(unsigned i=0;i<5;++i){
  nowNs=times[i];assert(e.notify(notifications[i],24,6,9,nowNs));
  if(i==1)assert(!r.waitResidency(true));
  if(i<4)assert(!e.retiredShortReceiveRefusal());
 }
 auto &v=e.events[0];assert(e.retiredShortReceiveRefusal() && !e.mayTransmit(t,v.endGp2,false));
 ++v.notifications[3][8];assert(!e.retiredShortReceiveRefusal());--v.notifications[3][8];
 r.txIdle=false;assert(!r.recoverShortReceiveRefusal(requested));r.txIdle=true;
 assert(r.recoverShortReceiveRefusal(requested) && v.recovered==3);
 h.controlMode=true;h.base=nowNs-uint64_t(v.endGp2-100000)*1000;
 assert(r.acquireReceiveResidency(true) && e.count==2 && e.uid()!=5219 && e.events[1].starts==1);
 assert(r.retireResidency());
}
int main(){
 for(unsigned fault=0;fault<5;++fault){
  Hal h;prepare(h);auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;t.homePhy=0;
  auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;
  h.controlMode=true;h.failedStart=true;h.deliverEnd=false;
  Runtime rt{&h};rt.action=11;assert(!rt.acquireResidency(h.gp2(),true));
  auto &event=e.events[0];assert(event.startWaitReason==5 && !event.starts && event.notificationCount==1);
  if(fault==1)event.dataSubmissions=1;
  if(fault==2)event.notificationDropped=1;
  if(fault==3)rt.txIdle=false;
  if(fault==4)event.notifications[0][20]=1;
  assert(rt.retireResidency()==!fault);
  assert(event.ends==0 && !e.mayTransmit(t,h.gp2(),false));
  if(fault){assert(e.blocked());continue;}
  assert(e.retiredStartRefusal() && !e.blocked());
  h.failedStart=false;h.deliverEnd=true;
  assert(rt.acquireReceiveResidency() && e.count==2 && e.events[1].starts==1);
  assert(rt.retireResidency());
  while(e.count<E::Capacity){assert(rt.acquireResidency(h.gp2()) && rt.retireResidency());}
  assert(rt.roomResidency() && e.historyDropped==1 && e.retiredThroughNs);

 }
 replayC125zvShortRefusal();
 replay149LongRefusal();
 replayC114EndedBeforeControlStart();
 replayC111EndedShortReceive();
 detachedRetirementMatrix();
 replayScanReceive(false);replayScanReceive(true);replayScanReceive(false,true);
 replaySplitShortReceiveRefusal();
 replayC65WholeRefusal(2);replayC65WholeRefusal(0x22);replayC65WholeRefusal(2,true);replayC65WholeRefusal(2,true,true);
 replayScanReceive(false,true,false);replayDetachedScanRefusal(true);replayDetachedScanRefusal(false);replayC51ShortReceive();
 {using namespace C47QualificationRefusal;E e;ItlP2p::SharedMacResources::Ticket t;
  t.serial=1;t.generation=11;t.dmaEpoch=12;t.mac=t.phy=1;t.role=6;t.separate=true;
  assert(e.reset(t) && e.beginAdd(t,123,requested));assert(!memcmp(e.events[0].add,add,sizeof(add)));
  e.beginCommand(0x29,0,152);e.reply(0x29,0,152,11,12,reply,sizeof(reply));
  assert(e.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),sizeof(reply),11,12));
  assert(e.notify(start,sizeof(start),11,12,startNs));e.events[0].startWaitReason=5;
  assert(!e.retiredStartRefusal());assert(e.notify(end,sizeof(end),11,12,endNs));assert(e.retiredStartRefusal());
  auto &v=e.events[0];++v.notificationDropped;assert(!e.retiredStartRefusal());--v.notificationDropped;
  ++e.physicalStops;assert(!e.retiredStartRefusal());--e.physicalStops;assert(e.retiredStartRefusal());
 }


 for(bool source:{false,true}){Hal h;prepare(h);h.controlMode=h.txSuccess=true;h.allowMif=source;h.refuseData=source?9:0;
  h.awdlListenerContextTrace.action=14;h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(r.controlTrial()==source);const auto &c=h.awdlListenerContextTrace.control;const auto &e=h.awdlListenerContextTrace.residency;
  assert(e.nativeData && e.historyDropped>0 && e.count<=E::Capacity);
  assert(c.qualificationRefusals==(source?9u:0u) && h.managementCalls==(source?3u:0u) && h.nativeCalls==(source?1u:0u));
  assert(h.created==h.destroyed && !itlSharedManagementTx);assert(r.retireResidency());
 }

 {Hal h;prepare(h);auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;h.awdlListenerContextTrace.action=14;
  Runtime r{&h};r.action=11;auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;
  uint8_t self[6];r.address(self);auto &c=h.awdlListenerContextTrace.control;assert(c.open(t,self,nowNs));c.nativeIdentity=true;
  c.endNs=nowNs+ItlAwdl::kSelfControlHorizonNs;
  assert(r.dataTrial()==ItlP2p::SharedControlSession::Qualification::Failed && c.qualificationStage==3 && !h.managementCalls && !h.prepared);
 }

 {Hal h;prepare(h);h.controlMode=true;h.dataStartDelay=45000000;auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;h.awdlListenerContextTrace.action=14;
  Runtime r{&h};r.action=11;auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;
  uint8_t self[6];r.address(self);auto &c=h.awdlListenerContextTrace.control;assert(c.open(t,self,nowNs));c.nativeIdentity=true;c.count=2;c.schedule.psf=c.schedule.mif=1;
  c.endNs=nowNs+ItlAwdl::kSelfControlHorizonNs+40000000;
  ItlAwdl::SelfControlInput in;const uint8_t peer[6]={2,0,0,0,0,2};memcpy(in.source,peer,6);in.generation=in.currentGeneration=6;
  in.epochGp2=in.nowGp2=h.gp2();in.epochHostNs=in.nowHostNs=nowNs;in.leaseEndNs=nowNs+9000000000ULL;in.subtype=3;in.selfMetric=600;
  uint8_t wire[ItlAwdl::kLinkIdentityLength];size_t bytes=0;assert(ItlAwdl::buildLinkIdentity(in,wire,sizeof(wire),bytes));assert(c.observe(wire,bytes,6,9,h.gp2(),nowNs));
  assert(r.dataTrial()==ItlP2p::SharedControlSession::Qualification::Failed && c.qualificationStage==8 && !h.managementCalls && !h.awdlListenerContextTrace.dataAttempted);
  r.releaseControl();assert(r.retireResidency() && h.created==h.destroyed);
 }
 // Exercise the whole production qualifier loop: history is reusable before BSD opens.
 {Hal h;prepare(h);h.controlMode=h.allowMif=h.txSuccess=true;h.mifAfter=16;
  h.awdlListenerContextTrace.action=14;h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(r.controlTrial());auto &e=h.awdlListenerContextTrace.residency;const auto &c=h.awdlListenerContextTrace.control;
  assert(e.nativeData && e.historyDropped>0 && c.count==2 && h.nativeCalls==1 && h.awdlListenerContextTrace.dataPassed);
  assert(h.managementCalls==3 && h.created==h.destroyed && !itlSharedManagementTx);assert(r.retireResidency());}
 for(unsigned fault=0;fault<8;++fault){
  Hal h;prepare(h);h.controlMode=h.allowMif=h.txSuccess=true;h.awdlListenerContextTrace.action=14;h.awdlListenerContextTrace.state.ticket.role=6;
  if(fault==0)h.refuseData=1;
  if(fault==1)h.invalidateDataModel=true;
  if(fault==2){h.refuseData=1;h.missingRefusalEnd=true;}
  if(fault==3){h.refuseData=1;h.malformedRefusal=true;}
  if(fault==4)h.dataSuccess=false;
  if(fault==6)h.invalidateQualificationOnEnd=true;
  if(fault==7)h.changeDataModel=true;
  Runtime r{&h};r.action=11;if(fault==5){r.txIdle=false;h.refuseData=1;}
  const bool ok=r.controlTrial();const auto &c=h.awdlListenerContextTrace.control;
  if(fault<2 || fault>=6){assert(ok && c.qualificationDeferrals>=1 && c.count==2 && h.managementCalls==3 && h.nativeCalls==1);
   assert(c.qualificationRefusals==(fault==0?1u:0u) && c.qualificationStage==12 && h.created==h.destroyed);if(fault==7)assert(h.dataDestination==3);}
  else {assert(!ok && !h.nativeCalls && !c.qualificationDeferrals);assert(c.qualificationStage==(fault==4?13:6));}
  h.deliverEnd=true;assert(r.retireResidency());if(itlSharedManagementTx){itlSharedManagementTx->evidence.owner.pending=false;r.releaseControl();}
 }

 {Hal h;prepare(h);h.controlMode=true;auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;
  auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));e.nativeData=true;Runtime r{&h};
  for(unsigned i=0;i<E::Capacity;++i){assert(r.beginResidency(false));assert(r.sendResidency(false));assert(r.waitResidency(true));assert(r.retireResidency());}
  assert(e.count==E::Capacity);
  r.txIdle=false;assert(!r.roomResidency()&&e.count==E::Capacity);r.txIdle=true;
  FakeTx held(&h);itlSharedManagementTx=&held;assert(!r.roomResidency());itlSharedManagementTx=nullptr;
  h.awdlSharedMacResources.valid=false;assert(!r.roomResidency());h.awdlSharedMacResources.valid=true;
  h.healthy=false;assert(!r.roomResidency());h.healthy=true;
  assert(r.roomResidency()&&e.count==E::Capacity-1&&e.historyDropped==1);
  assert(r.beginResidency(false)&&r.sendResidency(false)&&r.waitResidency(true)&&r.retireResidency());
 }
 for(bool success:{false,true}){Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.fragmentCycle=true;
  h.dataSuccess=success;h.awdlListenerContextTrace.action=13;h.awdlListenerContextTrace.state.ticket.role=6;
  Runtime r{&h};r.action=11;assert(r.controlTrial()==success);
  const auto &t=h.awdlListenerContextTrace;const auto &c=t.control;
  assert(c.nativeIdentity && c.count==2 && c.schedule.completed==2 && c.warmupDone);
  assert(t.dataAttempted && t.dataPassed==success && h.managementCalls==3);
  assert(ItlAwdl::dataPlainFrameValid(t.dataWire,sizeof(t.dataWire)));
  assert(t.dataWire[10]==2 && t.dataWire[15]==1 && t.dataWire[4]==2 && t.dataWire[9]==2);
  assert(c.reason==(success?0u:11u) && c.stopReason==ItlP2p::SharedControlSession::DataQualification);
  for(unsigned i=0;i<c.count;++i){const auto &f=c.frames[i];
   assert(f.bytes==ItlAwdl::kControlActionLength+sizeof(ItlAwdl::kLocalHtTlv)+18u+5u);}
  assert(r.retireResidency());
 }

 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.fragmentCycle=true;h.invalidateWarmupModel=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(r.controlTrial());const auto &c=h.awdlListenerContextTrace.control;const auto &l=h.awdlListenerContextTrace.residency;
  assert(!h.invalidateWarmupModel && c.warmupDone && c.warmup.submissionFragment==1 && c.warmupUid==l.events[2].uid);
  assert(c.phaseDeferrals>=2 && h.warmupCalls==1);assert(r.retireResidency());
 }

 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.fragmentCycle=true;h.modelAfterFirstFragment=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(r.controlTrial());const auto &c=h.awdlListenerContextTrace.control;const auto &l=h.awdlListenerContextTrace.residency;
  assert(c.warmupDone && c.warmup.submissionFragment==1 && c.warmupUid!=l.events[0].uid && h.warmupCalls==1);
  assert(c.schedule.completed==c.count && c.count>=2 && !c.reason);assert(r.retireResidency());
 }

 for(unsigned fault=0;fault<4;++fault){Hal h;prepare(h);h.failedStart=true;
  auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;auto &l=h.awdlListenerContextTrace.residency;assert(l.reset(t));
  Runtime r{&h};r.action=11;auto &c=h.awdlListenerContextTrace.control;c.active=c.warmupDone=true;
  uint8_t frame[243]={};assert(r.prepareControl(frame,sizeof(frame)));auto p=itlSharedManagementTx;
  assert(l.beginAdd(t,123,nowNs) && r.sendResidency(false) && !r.waitResidency(true));
  if(fault==0)p->evidence.owner.attempted=true;
  if(fault==1)p->evidence.submittedNs=1;
  if(fault==2)p->evidence.owner.pending=true;
  if(fault==3)c.schedule.pending=true;
  assert(!r.recoverAdmission() && itlSharedManagementTx==p && l.count==1 && !l.events[0].recovered);
  p->evidence.owner.pending=false;r.releaseControl();assert(h.created==h.destroyed && r.retireResidency());
 }

 for(unsigned refusals:{1u,3u,8u}){Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.refuseManagement=refusals;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  const bool passed=r.controlTrial();const auto &c=h.awdlListenerContextTrace.control;const auto &l=h.awdlListenerContextTrace.residency;
  unsigned tx=0,recovered=0;for(unsigned i=0;i<l.count;++i)if(E::read(l.events[i].add+8)==9){++tx;
   if(l.events[i].recovered==2){++recovered;assert(!l.events[i].starts && l.events[i].ends==1);}}
  assert(tx==E::TransmitBudget && recovered==refusals && h.refusedManagement==refusals);
  assert(c.count==E::TransmitBudget-refusals && c.schedule.completed==c.count);
  assert(passed==(refusals<8) && h.created==h.destroyed && !itlSharedManagementTx);
  if(refusals==8)assert(c.reason==5 && !h.managementCalls);else assert(!c.reason && c.schedule.psf && c.schedule.mif);
  assert(r.retireResidency());
 }
 for(bool missing:{false,true}){Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.refuseManagement=1;
  h.missingRefusalEnd=missing;h.malformedRefusal=!missing;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(!r.controlTrial());const auto &c=h.awdlListenerContextTrace.control;const auto &l=h.awdlListenerContextTrace.residency;
  assert(!c.count && c.reason==6 && !h.managementCalls && !l.events[l.count-1].recovered);
  assert(h.created==h.destroyed);h.deliverEnd=true;assert(r.retireResidency());
 }
 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.refuseManagement=1;h.invalidateModelOnTxStart=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(r.controlTrial());const auto &l=h.awdlListenerContextTrace.residency;unsigned recovered=0,receive=0;
  for(unsigned i=0;i<l.count;++i){if(l.events[i].recovered==2)++recovered;if(E::read(l.events[i].add+8)==4)++receive;}
  assert(recovered==1 && receive>1 && h.managementCalls>=2);assert(r.retireResidency());
 }

 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.invalidateModelOnTxStart=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(r.controlTrial());const auto &c=h.awdlListenerContextTrace.control;
  assert(c.count>=2 && c.count<8 && c.stopReason==ItlP2p::SharedControlSession::TransmitLimit);
  assert(h.warmupCalls==1 && h.created==h.destroyed && r.retireResidency());
 }

 for(bool completes:{false,true}){
  Hal h;prepare(h);Runtime r{&h};auto &lease=h.awdlListenerContextTrace.residency;
  const auto t=h.awdlListenerContextTrace.state.ticket;
  assert(lease.beginAdd(t,123,nowNs) && r.sendResidency(false));
  lease.nativeData=true;r.pendingUntil=completes?nowNs+4000000:UINT64_MAX;
  assert(r.waitResidency(true)==completes);
  if(completes)assert(nowNs>=r.pendingUntil);
 }

 for(unsigned reason:{1u,2u,3u,4u,5u,6u,7u,8u}){
  Hal h;prepare(h);Runtime r{&h};auto &l=h.awdlListenerContextTrace.residency;const auto t=h.awdlListenerContextTrace.state.ticket;
  assert(l.beginAdd(t,123,nowNs) && r.sendResidency(false));auto &event=l.events[0];
  if(reason==2)h.awdlSharedMacResources.valid=false;
  if(reason==3)h.healthy=false;
  if(reason==4)event.phase=E::Uncertain;
  if(reason==5)event.failures=1;
  if(reason==6)h.sleepResult=99;
  if(reason==7){h.deliverStart=false;h.deliverEnd=false;}
  if(reason==8){event.phase=E::Ended;event.ends=1;}
  assert(r.waitResidency(true)==(reason==1));assert(event.startWaitReason==reason && event.startWaitNs);
  assert(event.startWaitStation==(reason==3?64u:0u));assert(event.startWaitSleep==(reason==6?99u:0u));
  if(reason==3){h.healthy=true;assert(r.retireResidency());assert(event.startWaitReason==3 && event.startWaitStation==64);}
 }

 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.failFragment=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(r.controlTrial());const auto &c=h.awdlListenerContextTrace.control;const auto &l=h.awdlListenerContextTrace.residency;
  assert(c.count>=2 && c.schedule.completed==c.count && !c.reason);
  assert(l.count>1 && l.events[0].ends==1 && l.events[0].failures==2);assert(r.retireResidency());
 }
 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.failFragment=true;h.deliverEnd=false;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(!r.controlTrial());auto &l=h.awdlListenerContextTrace.residency;
  assert(!h.managementCalls && l.count==1 && l.blocked() && h.awdlListenerContextTrace.control.reason==7);
  h.deliverEnd=true;assert(r.retireResidency());
 }

 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.mifAfter=10;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(r.controlTrial());const auto &c=h.awdlListenerContextTrace.control;
  assert(c.warmupDone && h.warmupCalls==1 && c.count>=2 && c.count<8 && !c.reason);
  assert(c.stopReason==ItlP2p::SharedControlSession::ReceiveLimit && c.schedule.completed==c.count);
  assert(r.retireResidency());
 }
 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.failStartAfter=6;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(r.controlTrial());const auto &c=h.awdlListenerContextTrace.control;const auto &l=h.awdlListenerContextTrace.residency;
  assert(c.count>=2 && c.count<8 && !c.reason && c.stopReason==ItlP2p::SharedControlSession::TransmitLimit);
  unsigned recovered=0;for(unsigned i=0;i<l.count;++i)if(l.events[i].recovered==2)++recovered;
  assert(recovered && c.schedule.completed==c.count);assert(r.retireResidency());
 }
 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.warmupSuccess=false;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(!r.controlTrial());const auto &c=h.awdlListenerContextTrace.control;
  assert(h.warmupCalls==1 && !h.managementCalls && !c.warmupDone && c.reason==10 && !c.count);assert(r.retireResidency());
 }
 {Hal h;prepare(h);Runtime r{&h};itlSharedManagementTx=new FakeTx(&h);
  assert(!itlSharedManagementTx->calls);itlSharedManagementTx->evidence.owner.pending=true;
  r.releaseControl();assert(itlSharedManagementTx && h.destroyed==0);
  itlSharedManagementTx->evidence.owner.pending=false;r.releaseControl();assert(!itlSharedManagementTx && h.created==h.destroyed);
 }

 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.sourceOnly=true;h.txSuccess=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(r.controlTrial());assert(h.managementCalls==8);
  for(unsigned i=0;i<h.awdlListenerContextTrace.residency.count;++i)assert(!h.awdlListenerContextTrace.residency.events[i].witnesses);
  for(unsigned i=0;i<8;++i){const auto &f=h.awdlListenerContextTrace.control.frames[i];assert(!f.receiveRequired && f.eventScope==2 && !f.submissionFragment);}
  assert(r.retireResidency());
 }
 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.sourceOnly=true;h.txSuccess=true;
  h.awdlListenerContextTrace.action=12;h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(!r.controlTrial() && !h.managementCalls);assert(r.retireResidency());
 }

 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.advanceOnPrepare=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(!r.controlTrial());assert(h.managementCalls==1 && h.created==h.destroyed);
  assert(E::read(h.awdlListenerContextTrace.residency.events[h.awdlListenerContextTrace.residency.count-1].add+8)==9);assert(r.retireResidency());
 }

 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.fragmentCycle=true;h.nextUid=UINT32_MAX-1;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(!r.controlTrial());auto &l=h.awdlListenerContextTrace.residency;const auto &c=h.awdlListenerContextTrace.control;
  assert(h.managementCalls==1 && h.warmupCalls==1 && l.count==3 && l.events[0].fragmentSerial==2);
  assert(c.warmupUid==0 && c.warmup.submissionFragment==1 && l.frameUid[0]==l.events[2].uid && E::read(l.events[2].add+8)==9 && c.reason==3);assert(r.retireResidency());
 }

 for(unsigned scenario=0;scenario<5;++scenario){Hal h;prepare(h);h.controlMode=true;h.allowMif=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  if(scenario==4)h.endWithStartTx=E::ReceiveBudget;
  if(scenario==0)h.expireTx=1;
  if(scenario==1)h.slowTx=1;
  if(scenario==2)h.expireTx=E::ReceiveBudget;
  if(scenario==3){h.expireTx=1;h.endMissingAfterExpire=true;}
  assert(!r.controlTrial());auto &events=h.awdlListenerContextTrace.residency;
  if(scenario<2){assert(h.managementCalls==1 && events.events[2].recovered==1);
   assert(events.events[2].admissionStage==(scenario==0?3u:4u));
   if(scenario==1)assert(events.events[2].buildFailure==3);
   assert(events.events[3].uid!=events.events[2].uid && events.events[3].admissionStage==5);}
  if(scenario==4){assert(h.managementCalls==0 && events.count==1 && !events.events[0].witnesses);}
  if(scenario==2){unsigned tx=0;for(unsigned i=0;i<events.count;++i)if(E::read(events.events[i].add+8)==9)++tx;assert(h.managementCalls==0 && tx==E::TransmitBudget && events.count<=E::Capacity);
   assert(events.events[events.count-1].recovered==0);}
  if(scenario==3){assert(h.managementCalls==0 && events.blocked() && events.events[0].recovered==0);}
  h.deliverEnd=true;assert(r.retireResidency());assert(!itlSharedManagementTx && h.created==h.destroyed);
 }

 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.prepareFailure=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(!r.controlTrial());assert(h.managementCalls==0 && h.created==h.destroyed && !itlSharedManagementTx);assert(r.retireResidency());}
 {Hal h;prepare(h);Runtime r{&h};uint8_t frame[243]={};assert(r.prepareControl(frame,sizeof(frame)));
  auto p=itlSharedManagementTx;assert(p->calls==1 && !r.prepareControl(frame,sizeof(frame)));
  p->evidence.owner.pending=true;r.releaseControl();assert(itlSharedManagementTx==p && p->calls==0 && h.destroyed==0);
  p->evidence.owner.pending=false;itlSharedManagementTx=nullptr;delete p;assert(h.created==h.destroyed);}

 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;h.failedEnd=true;h.mifAfter=3;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(r.controlTrial());assert(h.managementCalls==8 && h.awdlListenerContextTrace.residency.count>=4);
  for(unsigned i=0;i<3;++i){const auto &e=h.awdlListenerContextTrace.residency.events[i];assert(e.starts==1 && e.ends==1 && e.failures==1);}
  assert(r.retireResidency());}
 for(bool use149:{false,true})for(bool witness:{false,true}){
  Hal h;prepare(h);h.controlMode=true;h.allowMif=witness;h.txSuccess=true;
  h.awdlListenerContextTrace.action=12;h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  r.probe149=use149;r.targetChannel=use149?149:6;
  assert(r.controlTrial()==witness);assert(h.managementCalls==(witness?1u:0u));
  assert(h.awdlListenerContextTrace.control.radioChannel==r.targetChannel);
  if(!witness)assert(h.awdlListenerContextTrace.control.reason==7);
  assert(!h.awdlListenerContextTrace.control.active && !h.awdlListenerContextTrace.control.count);
  assert(r.retireResidency());
 }
 {Hal h;prepare(h);h.controlMode=true;h.failedEnd=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(!r.controlTrial());assert(h.managementCalls==0);
  assert(h.awdlListenerContextTrace.residency.count==E::ReceiveBudget);assert(r.retireResidency());}
 {Hal h;prepare(h);h.controlMode=true;auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;
  Runtime r{&h};r.action=11;assert(h.awdlListenerContextTrace.residency.reset(t));uint8_t src[6];r.address(src);assert(h.awdlListenerContextTrace.control.open(t,src,nowNs));
  nowNs+=1500000000ULL;assert(r.acquireReceiveResidency() && h.calls==1);assert(r.retireResidency());
  const auto calls=h.calls;nowNs=h.awdlListenerContextTrace.control.endNs-ItlAwdl::kSelfControlHorizonNs;assert(!r.acquireReceiveResidency() && h.calls==calls);}

 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.txSuccess=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(r.controlTrial());assert(h.managementCalls==8 && h.removeCalls==0);
  assert(h.awdlListenerContextTrace.control.schedule.completed==8);assert(r.retireResidency());
  assert(!h.awdlListenerContextTrace.residency.blocked());}
 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;h.mifAtLastEnd=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(!r.controlTrial());assert(h.managementCalls==0);assert(r.retireResidency());}
 {Hal h;prepare(h);h.controlMode=true;h.allowMif=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  assert(!r.controlTrial());assert(h.managementCalls==1 && h.removeCalls==0);
  assert(h.awdlListenerContextTrace.residency.events[2].ends==0);assert(r.retireResidency());assert(h.awdlListenerContextTrace.residency.events[2].ends==1);}
 for(unsigned fault=0;fault<3;++fault){Hal h;prepare(h);h.controlMode=true;h.allowMif=true;
  h.awdlListenerContextTrace.state.ticket.role=6;Runtime r{&h};r.action=11;
  if(fault==0)h.failedStart=true;
  if(fault==1){h.deliverStart=false;h.deliverEnd=false;}
  if(fault==2)h.deliverEnd=false;
  assert(!r.controlTrial());assert(h.managementCalls==0);
  auto &e=h.awdlListenerContextTrace.residency;
  if(fault==2){assert(e.blocked());assert(!r.retireResidency());}
  h.deliverEnd=true;assert(r.retireResidency());assert(!e.blocked());
 }
 for(bool allow:{false,true}){Hal h;prepare(h);h.controlMode=true;h.allowMif=allow;
  auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;Runtime r{&h};r.action=11;
  assert(!r.controlTrial());auto &e=h.awdlListenerContextTrace.residency;
  assert(E::read(e.events[0].add+8)==4);
  assert(h.managementCalls==(allow?1u:0u));assert(allow?h.awdlListenerContextTrace.control.observed>0:h.awdlListenerContextTrace.control.observed==0);
  assert(r.retireResidency());
 }

 {Hal h;prepare(h);auto &t=h.awdlListenerContextTrace.state.ticket;t.role=6;
  auto &e=h.awdlListenerContextTrace.residency;assert(e.reset(t));Runtime r{&h};r.action=11;
  assert(r.acquireReceiveResidency());assert(E::read(e.events[0].add+8)==4);
  assert(E::read(e.events[0].add+28)==128);assert(E::read(e.events[0].add+16)==64 && e.events[0].add[33]==2);assert(!e.mayTransmit(t,100001));
  assert(!e.completionInWindow(nowNs));assert(r.retireResidency());
  assert(r.acquireResidency(0));assert(E::read(e.events[1].add+8)==9);assert(e.mayTransmit(t,100001));
  assert(r.retireResidency());assert(r.acquireReceiveResidency());assert(r.retireResidency());}

 Hal h;prepare(h);Runtime r{&h};auto &t=h.awdlListenerContextTrace.state.ticket;auto &e=h.awdlListenerContextTrace.residency;
 assert(r.acquireResidency(0) && h.calls==1 && e.mayTransmit(t,100001));
 const auto guardedEnd=e.events[e.count-1].startGp2+E::DurationTu*1024-E::GuardUs;
 assert(e.mayTransmit(t,guardedEnd-4001,false,4000));
 assert(!e.mayTransmit(t,guardedEnd-4000,false,4000) && e.mayTransmit(t,guardedEnd-4000,false,2000));
 assert(!e.mayTransmit(t,guardedEnd-2000,false,2000));
 assert(r.acquireResidency(100002) && h.calls==1 && !r.noDataResources(t));
 assert(r.acquireResidency(112384) && h.calls==2); // Wait for old END, then request a fresh window.
 assert(r.retireResidency() && h.calls==2 && !e.blocks(t));
 assert(!r.noDataResources(t));h.awdlListenerStation.held=false;assert(r.noDataResources(t));
 Hal missingStart;prepare(missingStart);missingStart.deliverStart=false;missingStart.deliverEnd=false;Runtime a{&missingStart};
 assert(!a.acquireResidency(0) && missingStart.awdlListenerContextTrace.residency.blocked());
 missingStart.deliverEnd=true;assert(a.retireResidency());
 Hal missingEnd;prepare(missingEnd);Runtime b{&missingEnd};assert(b.acquireResidency(0));missingEnd.deliverEnd=false;
 assert(!b.retireResidency() && !b.noDataResources(missingEnd.awdlListenerContextTrace.state.ticket));
 assert(missingEnd.awdlListenerContextTrace.residency.blocked());
 Hal failed;prepare(failed);failed.failedStart=true;Runtime c{&failed};assert(!c.acquireResidency(0));assert(c.retireResidency());
 Hal changed;prepare(changed);changed.awdlSharedMacResources.valid=false;Runtime d{&changed};assert(!d.acquireResidency(0));
 Hal foreign;prepare(foreign);Runtime f{&foreign};assert(f.acquireResidency(0));++foreign.awdlListenerContextTrace.state.ticket.serial;
 assert(!f.retireResidency() && !f.noDataResources(foreign.awdlListenerContextTrace.state.ticket));
 Hal revoked;prepare(revoked);revoked.revokeOnStart=true;Runtime g{&revoked};assert(!g.acquireResidency(0));
 puts("PASS actual residency acquire/wait/retire and resource-release gate: no START/no TX, bounded waits, reuse only within guard, END required before station teardown");
}
