#include <cassert>
#include <cstring>
#include <cstdio>
#include <initializer_list>
#include "coexistence-native-abi.hpp"
#include "ListenerContextTrace.hpp"
static uint64_t nowNs=1000000000ULL;
static uint64_t itlAwdlRocNowNs(){return nowNs;}
static constexpr unsigned kMillisecondScale=1,THREAD_UNINT=0,THREAD_TIMED_OUT=1,THREAD_AWAKENED=2,IWM_DEVICE_SYSTEM_TIME_REG=0;
static void clock_interval_to_deadline(unsigned n,unsigned,uint64_t *out){*out=nowNs+uint64_t(n)*1000000;}
static uintptr_t current_thread(){return 123;}
static void nanoseconds_to_absolutetime(uint64_t ns,uint64_t *out){*out=ns;}
struct Hal;
struct Gate {Hal *h;unsigned commandSleep(void*,uint64_t,unsigned);};
struct Hal {
 enum Mode {Success,EarlyWake,Exact,Late,DeadlineFlush,AckOnly,End,Fragment,NextFragment,StartReject}mode=Success;
 unsigned refills=0,action=11,sleeps=0,flushes=0,publishes=0;int com=0;
 ItlP2p::ListenerContextTrace awdlListenerContextTrace;Gate gate{this};
 Gate *getMainCommandGate(){return &gate;}
 bool iwm_nic_lock(int*){return true;}void iwm_nic_unlock(int*){}
 uint32_t iwm_read_prph(int*,unsigned){return 100100;}
};
struct ItlSharedManagementTx {
 ItlP2p::SharedMacResources::Ticket ticket;Hal *hal;unsigned calls=0;bool stopped=false,probe149=false,native149=false;void *held=this;ItlP2p::SharedManagementTx evidence;
 unsigned queueId=2;void doorbell(){assert(queueId==19);}
 struct Batch {unsigned notifiedCount,count;bool refillReady=false,refillClosed=false;bool owns(ItlSharedManagementTx &){return true;}} *pair=nullptr;
 explicit ItlSharedManagementTx(Hal *h):hal(h){}
 bool startFrame(const ItlP2p::SharedMacResources::Ticket &t,const uint8_t*,unsigned,const uint8_t*,size_t n){
  ticket=t;auto &lease=hal->awdlListenerContextTrace.residency;evidence.residencyEventScope=hal->action==11?(n==40?1:ItlP2p::ListenerTimeEvent::read(lease.events[0].add+8)==9?2:0):0;evidence.residencyReceiveRequired=hal->action==12;if(n>40 || hal->action==12 || hal->action==11){auto &l=hal->awdlListenerContextTrace.residency;evidence.residencyUid=l.uid();evidence.residencyFragment=l.events[0].fragmentSerial;}return hal->mode!=Hal::StartReject && evidence.begin(t.generation,t.dmaEpoch,t.serial,0,nowNs,uint16_t(n));}
 bool start(const ItlP2p::SharedMacResources::Ticket&t,const uint8_t*s,uint32_t,unsigned ch){return startFrame(t,s,ch,nullptr,40);}
 void schedulerSnapshot(unsigned phase){assert(!evidence.owner.pending || nowNs>=evidence.owner.deadlineNs);evidence.scheduler[phase].result=4;}
 void publish(){if(hal->action==11 && evidence.owner.pending)assert(nowNs>=evidence.owner.deadlineNs);++hal->publishes;}
 void complete(uint32_t status){auto &l=hal->awdlListenerContextTrace.residency;evidence.residencyCompletion=!evidence.residencyRevoked && (evidence.residencyEventScope?l.eventCompletionInWindow(evidence.residencyUid,nowNs,evidence.residencyEventScope):l.submissionCurrent(evidence.residencyUid,evidence.residencyFragment,evidence.residencyReceiveRequired) && l.completionInWindow(nowNs,evidence.residencyReceiveRequired));evidence.status=status;evidence.completedNs=nowNs;evidence.reclaimed=1;evidence.owner.complete(5,2,0);held=nullptr;}
};
static ItlSharedManagementTx *itlSharedManagementTx=nullptr;
unsigned Gate::commandSleep(void*,uint64_t deadline,unsigned){
 ++h->sleeps;nowNs=deadline;auto p=itlSharedManagementTx;assert(p);
 if((h->action==11 || h->action==12) && !h->flushes){
  const auto &e=h->awdlListenerContextTrace.residency.events[0];
  assert(deadline==e.startNs+ItlP2p::ListenerTimeEvent::read(e.add+28)*1024000ULL && !p->evidence.freshDeadlineNs);
  if(h->mode==Hal::Success || h->mode==Hal::Fragment || h->mode==Hal::NextFragment || h->mode==Hal::EarlyWake)nowNs=p->evidence.submittedNs+(p->evidence.residencyEventScope==2?6000000:36000000);
 }
 if(h->mode==Hal::EarlyWake && h->sleeps==1){if(p->pair)p->pair->refillReady=true;nowNs=p->evidence.submittedNs+1000000;return THREAD_AWAKENED;}
 if(h->mode==Hal::Success || h->mode==Hal::EarlyWake){nowNs-=1000;p->complete(1);}
 if(h->mode==Hal::Exact)p->complete(1);
 if(h->mode==Hal::Late){nowNs+=2000000;p->complete(1);}
 if(h->mode==Hal::Fragment || h->mode==Hal::NextFragment){auto &l=h->awdlListenerContextTrace.residency;auto &e=l.events[0];ItlP2p::ListenerTimeEvent::closeFragment(e,101000,nowNs);if(!p->evidence.residencyEventScope)p->evidence.residencyRevoked=1;
  if(h->mode==Hal::NextFragment){++e.fragmentSerial;e.fragmentOpen=1;e.fragmentStartGp2=101000;e.fragmentStartNs=nowNs;assert(l.noteReceive(l.ticket,101001,nowNs));}
  if(p->evidence.residencyEventScope)p->complete(1);}
 if(h->mode==Hal::End){auto &e=h->awdlListenerContextTrace.residency.events[0];e.phase=ItlP2p::ListenerTimeEvent::Ended;e.endWhilePending=1;}
 return THREAD_TIMED_OUT;
}
struct Runtime {
 Hal *h;unsigned action=11,targetChannel=6;bool probe149=false,native149=false;
 void tryNativeFollower(ItlSharedManagementTx &p,const uint8_t *){assert(p.pair && !p.pair->refillReady && p.evidence.owner.pending);++h->refills;}
 unsigned reasons=0;unsigned stationReasons(){return reasons;}
 bool stationCurrent(){return !reasons;}bool activeTransmitAllowed(){return true;}
 bool address(uint8_t s[6]){memset(s,0,6);s[0]=2;return true;}
 bool flushExpiredManagement(){
  auto &lease=h->awdlListenerContextTrace.residency;auto p=itlSharedManagementTx;
  if(!lease.beginFlush(lease.ticket,current_thread(),nowNs,p->evidence.residencyRevoked))return false;
  ++h->flushes;lease.beginCommand(0x1e,0,4);uint8_t ack[8]={};ItlP2p::ListenerTimeEvent::word(ack,4);ack[4]=0x1e;ack[6]=4;
  lease.reply(0x1e,0,4,5,6,ack,8);assert(lease.finishFlush(0,5,6));
  if(h->mode!=Hal::AckOnly){nowNs+=100000;p->complete(142);}return true;
 }
#include "listener-management-wait-method.inc"
};
static void setup(Hal &h){
 auto &t=h.awdlListenerContextTrace.state.ticket;t.serial=3;t.generation=5;t.dmaEpoch=6;t.mac=1;t.phy=1;t.homePhy=0;t.role=6;t.separate=true;
 auto &l=h.awdlListenerContextTrace.residency;assert(l.reset(t));assert(l.beginAdd(t,123,nowNs-100000,true));l.thread=0;
 auto &e=l.events[0];e.phase=ItlP2p::ListenerTimeEvent::Running;e.starts=1;e.startNs=nowNs-100000;e.startGp2=100000;e.uid=10;e.uidKnown=1;e.fragmentSerial=1;e.fragmentOpen=1;e.fragmentStartGp2=100000;e.fragmentStartNs=e.startNs;
 assert(l.noteReceive(t,100050,nowNs-50000));e.admissionStage=5;e.admissionBeforeNs=nowNs;
}
int main(){
 for(auto mode:{Hal::Success,Hal::End,Hal::Exact,Hal::Late,Hal::DeadlineFlush,Hal::AckOnly}){
  nowNs=1000000000ULL;Hal h;h.mode=mode;setup(h);Runtime r{&h};h.awdlListenerContextTrace.action=11;
  auto &e=h.awdlListenerContextTrace.residency.events[0];ItlP2p::ListenerTimeEvent::word(e.add+8,9);
  ItlP2p::ListenerTimeEvent::word(e.add+28,16);e.add[33]=0;e.fragmentSerial=e.fragmentOpen=0;
  uint8_t frame[243]={};assert(r.managementTrial(frame,sizeof(frame))==(mode==Hal::Success));
  auto p=itlSharedManagementTx;assert(p->evidence.residencyEventScope==2 && !p->evidence.residencyFragment);
  if(mode==Hal::AckOnly){assert(p->evidence.owner.pending && !p->evidence.reclaimed);p->evidence.owner.deviceQuiesced();}
  else assert(!p->evidence.owner.pending && p->evidence.reclaimed);
  if(mode==Hal::Success)assert(p->evidence.residencyCompletion && !h.flushes);
  if(mode==Hal::DeadlineFlush || mode==Hal::AckOnly)assert(h.flushes==1 && e.flushReason==4);
  if(mode==Hal::End)assert(h.flushes==1 && e.flushReason==1);
  delete p;itlSharedManagementTx=nullptr;
 }
 for(auto mode:{Hal::Success,Hal::Fragment,Hal::NextFragment,Hal::End,Hal::DeadlineFlush,Hal::AckOnly}){
  nowNs=1000000000ULL;Hal h;h.action=11;h.mode=mode;setup(h);Runtime r{&h};
  h.awdlListenerContextTrace.action=11;auto &e=h.awdlListenerContextTrace.residency.events[0];
  e.admissionStage=6;e.witnesses=0;e.witnessNs=0;
  uint8_t frame[40]={};const bool passed=mode==Hal::Success || mode==Hal::Fragment || mode==Hal::NextFragment;
  assert(r.managementTrial(frame,sizeof(frame))==passed);
  auto p=itlSharedManagementTx;assert(!p->calls && !p->evidence.residencyReceiveRequired);
  if(mode==Hal::AckOnly){assert(p->evidence.owner.pending && !p->evidence.reclaimed);p->evidence.owner.deviceQuiesced();}
  else assert(!p->evidence.owner.pending && p->evidence.reclaimed);
  assert(p->evidence.residencyEventScope && h.flushes==(passed?0u:1u));delete p;itlSharedManagementTx=nullptr;
 }

 for(auto mode:{Hal::Success,Hal::EarlyWake,Hal::Exact,Hal::Late,Hal::DeadlineFlush,Hal::AckOnly,Hal::End,Hal::Fragment,Hal::NextFragment,Hal::StartReject}){
  nowNs=1000000000ULL;Hal h;h.mode=mode;setup(h);Runtime r{&h};
  ItlSharedManagementTx::Batch batch{8,8};
  itlSharedManagementTx=new ItlSharedManagementTx(&h);if(mode==Hal::EarlyWake)itlSharedManagementTx->pair=&batch;
  itlSharedManagementTx->calls=1;uint8_t frame[243]={};const bool ok=r.managementTrial(frame,sizeof(frame));auto p=itlSharedManagementTx;
  assert(ok==(mode==Hal::Success || mode==Hal::EarlyWake));assert(p->calls==1 && h.publishes==1);
  if(mode==Hal::Success)assert(p->evidence.reclaimed==1 && !h.flushes && p->evidence.completedNs>p->evidence.submittedNs+2000000 && !p->evidence.freshDeadlineNs);
  if(mode==Hal::EarlyWake)assert(h.sleeps==2 && h.refills==1);
  if(mode==Hal::Late || mode==Hal::Exact)assert(p->evidence.error==131 && p->evidence.reclaimed==1 && !h.flushes);
  if(mode==Hal::DeadlineFlush || mode==Hal::AckOnly){assert(h.flushes==1 && h.awdlListenerContextTrace.residency.events[0].flushReason==4);}
  if(mode==Hal::Fragment || mode==Hal::NextFragment)assert(h.flushes==1 && h.awdlListenerContextTrace.residency.events[0].flushReason==3 && p->evidence.residencyRevoked);
  if(mode==Hal::End)assert(h.flushes==1 && h.awdlListenerContextTrace.residency.events[0].flushReason==1);
  if(mode==Hal::DeadlineFlush)assert(h.sleeps==1); // Synchronous reclaim during DROP ends the wait.
  if(mode==Hal::AckOnly){assert(p->evidence.owner.pending && !p->evidence.reclaimed && p->evidence.error==124);p->evidence.owner.deviceQuiesced();}
  else assert(!p->evidence.owner.pending);
  delete p;itlSharedManagementTx=nullptr;
 }
 for(bool probe149:{false,true})for(auto mode:{Hal::Success,Hal::Fragment,Hal::DeadlineFlush}){
  nowNs=1000000000ULL;Hal h;h.action=12;h.mode=mode;setup(h);Runtime r{&h};
  h.awdlListenerContextTrace.action=12;h.awdlListenerContextTrace.residency.events[0].admissionStage=6;
  r.probe149=probe149;r.targetChannel=probe149?149:6;
  uint8_t probe[40]={};assert(r.managementTrial(probe,sizeof(probe))==(mode==Hal::Success));
  auto p=itlSharedManagementTx;assert(p->evidence.reclaimed && !p->evidence.owner.pending && !p->evidence.freshDeadlineNs);
  assert(p->probe149==probe149);
  assert(h.flushes==(mode==Hal::Success?0u:1u));
  assert(h.awdlListenerContextTrace.residency.events[0].flushReason==(mode==Hal::Success?0u:mode==Hal::Fragment?3u:4u));
  delete p;itlSharedManagementTx=nullptr;
 }
 nowNs=1000000000ULL;Hal h;h.action=9;setup(h);Runtime r{&h};r.action=9;
 assert(r.managementTrial());assert(h.publishes==2 && !h.flushes && !itlSharedManagementTx->evidence.freshDeadlineNs);
 delete itlSharedManagementTx;itlSharedManagementTx=nullptr;
 puts("PASS production management wait: live-ROC 36ms completion, whole-event limit refusal, bounded DROP once, ACK does not free DMA, END DROP, start failure, legacy unchanged");
}
