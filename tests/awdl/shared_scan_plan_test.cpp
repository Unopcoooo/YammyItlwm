#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "SharedScanPlan.hpp"
using ItlAwdl::SharedScanPlan;
constexpr unsigned IWM_TX_RING_COUNT=4;
struct ItlIwm {
 SharedScanPlan awdlScanPlan;
 bool dmaDetaching=false;
 struct Loop {bool gated=true;bool inGate(){return gated;}}loop;
 Loop *getMainWorkLoop(){return &loop;}
 struct {struct {bool busy=false;bool blocked(){return busy;}}residency;}awdlListenerContextTrace;
 struct {struct {void *desc=(void *)1,*cmd=(void *)1;unsigned queued=0,cur=0,tail=0;
   struct {void *m=nullptr,*in=nullptr;bool commandPending=false;}data[IWM_TX_RING_COUNT];}txq[3];
  struct {void *vaddr=(void *)1;}sched_dma;}com;
 bool awdlSharedScanQuiet();
};
static void *itlSharedManagementTx=nullptr;
#include "shared-scan-quiet.inc"
int main(){
 uint8_t all[32]={},request[32]={},name[32]={};
 for(unsigned c:{1u,6u,11u,36u,40u,44u,48u,149u,153u,157u,161u})SharedScanPlan::add(all,c);
 SharedScanPlan p;assert(p.begin(7,all,false,false,false,0,name,request));
 unsigned completed=0;uint32_t prior=0;
 while(p.any()){
  assert(p.prepare(true)&&p.yield&&!p.submitted);
  unsigned chosen=0;
  for(unsigned c=1;c<256;++c)if(p.accepts(c)){assert(!chosen);chosen=c;}
  assert(chosen&&p.uid!=prior&&!p.complete(p.uid));
  assert(p.start()&&!p.start());assert(!p.prepare(true));
  assert(!p.complete(prior));assert(p.complete(p.uid)&&!p.complete(p.uid));
  assert(!p.accepts(255)&&!p.yield);prior=p.uid;++completed;
 }
 assert(completed==11&&!p.waiting);p.clear();assert(p.sequence==11&&!p.active);
 SharedScanPlan::add(request,6);name[0]='x';
 assert(p.begin(8,request,true,true,true,1,name,request));
 assert(p.matches(8,true,true,true,1,name,request));
 assert(!p.matches(9,true,true,true,1,name,request));
 name[0]='y';assert(!p.matches(8,true,true,true,1,name,request));name[0]='x';
 assert(!p.matches(8,false,true,true,1,name,request));
 assert(p.prepare(true)&&p.accepts(6)&&!p.accepts(1));assert(p.start());
 assert(p.complete(p.uid)&&!p.any());p.clear();
 for(bool probes:{false,true}){
  assert(p.begin(9,all,true,probes,true,0,nullptr,request));
  p.background=true;
  assert(p.prepare(true)&&!p.passiveBackgroundSlice());
  assert(p.start()&&p.passiveBackgroundSlice()==!probes);
  assert(p.complete(p.uid)&&p.waiting&&!p.passiveBackgroundSlice());
  p.clear();
 }
 // A queued server reply or an ongoing upload holds the radio between physical
 // slices. The request limit must survive prepare(), even if traffic never stops.
 {
  constexpr uint64_t ms=1000000,quiet=2000*ms,cycle=1048576000,budget=10000*ms,start=100*ms;
  auto delay=[&](uint64_t now,uint64_t service){return p.receiveDelayMs(now,service,quiet,cycle,budget);};
  assert(p.begin(9,all,true,false,true,0,nullptr,request) && p.prepare(true));
  assert(!delay(start,0) && !delay(start,start+1));
  assert(delay(start,start)==2000 && delay(start+quiet-1,start)==1 && !delay(start+quiet,start));
  assert(delay(start+budget-ms,start+budget-ms)==1);
  assert(!delay(start+budget,start+budget));
  assert(p.start() && p.complete(p.uid) && p.prepare(true));
  assert(delay(start+budget,start+budget)==1049);
  assert(!delay(start+budget+cycle,start+budget+cycle));
  p.clear();assert(!p.receiveDeadlineNs && !p.sliceDeadlineNs);
 }
 // If AWDL turns off between segments, finish every remaining channel normally.
 assert(p.begin(9,all,false,false,false,0,nullptr,nullptr));
 assert(p.prepare(false)&&p.start());assert(p.accepts(6)&&p.accepts(161));
 assert(p.complete(p.uid)&&!p.any());p.clear();
 assert(!p.begin(0,all,false,false,false,0,nullptr,nullptr));
 p.sequence=0xff;assert(p.begin(10,request,false,false,false,0,nullptr,nullptr));
 assert(p.prepare(true)&&p.uid==0x100&&p.start()&&p.complete(p.uid));p.clear();
 uint32_t last=0;
 for(unsigned lap=0;lap<4096;++lap){
  assert(p.begin(11,request,false,false,false,0,nullptr,nullptr)&&p.prepare(true));
  assert((p.uid&0xffff0000u)==0&&(p.uid&255u)==0&&p.uid&&p.uid!=last);
  last=p.uid;assert(p.start()&&p.complete(p.uid)&&!p.any());p.clear();
 }
 ItlIwm h;assert(h.awdlSharedScanQuiet());
 itlSharedManagementTx=&h;assert(!h.awdlSharedScanQuiet());itlSharedManagementTx=nullptr;
 h.awdlListenerContextTrace.residency.busy=true;assert(!h.awdlSharedScanQuiet());h.awdlListenerContextTrace.residency.busy=false;
 auto &q=h.com.txq[2];q.queued=1;assert(!h.awdlSharedScanQuiet());q.queued=0;
 q.cur=1;assert(!h.awdlSharedScanQuiet());q.tail=1;assert(h.awdlSharedScanQuiet());
 for(auto &d:q.data){d.m=&h;assert(!h.awdlSharedScanQuiet());d.m=nullptr;
  d.in=&h;assert(!h.awdlSharedScanQuiet());d.in=nullptr;
  d.commandPending=true;assert(!h.awdlSharedScanQuiet());d.commandPending=false;}
 h.dmaDetaching=true;assert(!h.awdlSharedScanQuiet());h.dmaDetaching=false;
 h.loop.gated=false;assert(!h.awdlSharedScanQuiet());
 puts("PASS whole-scan continuation, per-channel progress, stale/duplicate UID refusal, changed-request isolation and actual DMA/time-event quiescence guard");
}
