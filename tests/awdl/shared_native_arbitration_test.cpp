#include <cassert>
#include <memory>
#include <cstdio>
#include <cstring>
#include "coexistence-native-abi.hpp"
#include "ListenerTimeEvent.hpp"
#include "NativeDiscoverySession.hpp"
#include "BoundedControlSchedule.hpp"
#include "SharedNativeDiscovery.hpp"
using namespace ItlAwdl;
constexpr int THREAD_TIMED_OUT=1,THREAD_AWAKENED=0,THREAD_UNINT=0,kMillisecondScale=1000000;
static void clock_interval_to_deadline(unsigned t,unsigned scale,uint64_t *out){*out=uint64_t(t)*scale;}
static void *itlSharedManagementTx=nullptr;
struct Replay {
 SharedNativeDiscovery n;
 ItlP2p::ListenerTimeEvent e;
 std::unique_ptr<NativeDiscoverySession> session=std::make_unique<NativeDiscoverySession>();
 NativeDiscoverySession &d=*session;
 struct {SharedNativeDiscovery::HomeBeacon homeBeacon;} awdlSharedNative;
 struct Host {int control=0;} awdlListenerContextTrace;
 bool current=true,station=true,native149=false,retried149Control=false,retriedFirstControl=false;
 bool ringIdle=true,retirement=true,failFirst=false;
 unsigned retirements=0;
 bool awdlSharedNativeRoleReady(){return current;}
 bool stationCurrent(){return station;}
 bool queueIdle(){return ringIdle;}
 bool retireResidency(){++retirements;if(retirement)e.events[e.count-1].phase=e.Ended;return retirement;}
 int awdlHostSearchStopPending=0;bool awdlSharedNativeCurrent(bool=false){return current;}unsigned stationMask=0,pendingChecks=0,scanChecks=0;
 uint32_t stationReasons(bool *pending){
  if(scanChecks){--scanChecks;*pending=false;return 64;}
  *pending=pendingChecks!=0;
  if(*pending){--pendingChecks;auto mask=stationMask;if(!pendingChecks && mask==64)stationMask=0;return 256|mask;}
  return station?stationMask:8;
 }
#include "native-station-wait.inc"
 unsigned mode=0,calls=0,sleeps=0,visits=0,taken=0,skippedRx=0;
 uint64_t now=2000000000ULL,sampled=0;
 struct {unsigned sc_flags=0;}com;
 Replay *h=this;
 uint32_t generation(){return 5;}
 uint64_t itlAwdlRocNowNs(){return now;}
 Replay *getMainCommandGate(){return this;}
 int commandSleep(void *,uint64_t delay,int){now+=delay;++sleeps;return mode==4?0:THREAD_TIMED_OUT;}
 void event(){if(e.count<e.Capacity)e.word(e.events[e.count++].add+8,9);}
 bool servicePeerBa(uint64_t){return false;}
 bool nativeSend(unsigned kind){
  ++calls;
  if(failFirst && calls==1){n.windowMiss=n.retryAfterEnd=n.lastSubmitted=false;return false;}
  if(mode){n.windowMiss=mode!=2;n.retryAfterEnd=mode==5;n.lastSubmitted=mode==3||mode==5;return false;}
  assert(n.schedule.publish(BoundedControlSchedule::Kind(kind),5,now,64));
  assert(n.schedule.complete(true));event();++n.count;now+=20000000;return true;
 }
 void run(){
  const bool submitted=true;const auto end=n.schedule.endNs;
  for(unsigned turn=0;turn<5;++turn){
   if(!(
#include "shared-native-loop-condition.inc"
   ))break;
   now+=200000000;const auto tick=now;sampled=now;bool retry149Control=false;
#include "shared-native-arbitration.inc"
   if(retry149Control)++skippedRx;++visits;assert(dataTick==now);if(calls&&!mode)assert(dataTick>sampled);
   NativeDiscoverySession::Packet packet;
   if(d.takeTx(dataTick,packet)){assert(packet.length==54);++taken;event();++n.count;break;}
  }
 }
 void setup(){
  n.count=2;
  e.nativeData=true;
  const uint8_t local[]={2,0,0,0,0,1},peer[]={2,0,0,0,0,2};
  assert(n.schedule.arm(5,now-1000000000ULL,now+3000000000ULL,64));
  for(unsigned i=0;i<3;++i)event();
  assert(d.begin(1,1,5,local,now-1000000000ULL,now+3000000000ULL));d.open=true;
  auto &key=d.peers[0].key;memcpy(key.mac,peer,6);key.generation=5;key.epoch=1;
  assert(nativePeerIpv6FromMac(peer,key.ip));d.peers[0].prepared=d.peers[0].published=true;
  uint8_t eth[54]={};memcpy(eth,peer,6);memcpy(eth+6,local,6);eth[12]=0x86;eth[13]=0xdd;
  eth[14]=0x60;eth[20]=59;eth[21]=64;assert(nativePeerIpv6FromMac(local,eth+22));memcpy(eth+38,key.ip,16);
  assert(d.offer(eth,54,now));
 }
};
int main(){
 {Replay r;r.scanChecks=2;assert(r.nativeStationCurrent(r.now+10000000)&&r.sleeps==2);}
 {Replay r;r.scanChecks=2;r.awdlHostSearchStopPending=1;assert(!r.nativeStationCurrent(r.now+10000000)&&r.sleeps==0);}
 {Replay r;r.pendingChecks=2;assert(r.nativeStationCurrent(r.now+10000000)&&r.sleeps==2);}
 {Replay r;r.pendingChecks=2;r.stationMask=64;assert(r.nativeStationCurrent(r.now+10000000)&&r.sleeps==2);}
 {Replay r;r.pendingChecks=2;r.stationMask=8;assert(!r.nativeStationCurrent(r.now+10000000)&&!r.sleeps);}
 {Replay r;r.pendingChecks=2;assert(!r.nativeStationCurrent(r.now+3000000)&&r.sleeps==1);}
 {Replay r;r.pendingChecks=1;r.current=false;assert(!r.nativeStationCurrent(r.now+10000000)&&r.sleeps==1);}
 // Replay the scheduler decision with a complete refused TX visit.
 for(unsigned mode=0;mode<4;++mode){
  Replay r;r.setup();r.mode=1;r.native149=mode!=0;r.retried149Control=mode==2;
  auto &e=r.e;e.ticket.role=6;auto &v=e.events[e.count-1];
  v.phase=ItlP2p::ListenerTimeEvent::Ended;v.uidKnown=1;v.uid=42;v.ends=1;v.failures=2;
  v.startWaitReason=5;v.notificationCount=2;v.addReceipt.slot=2;v.addReceipt.replies=1;v.addReceipt.bytes=24;
  for(unsigned i=0;i<2;++i){e.word(v.notifications[i]+8,v.uid);e.word(v.notifications[i]+12,e.ticket.mac);e.word(v.notifications[i]+16,i+1);}
  if(mode==3)v.notificationDropped=1;
  r.run();assert(r.skippedRx==unsigned(mode==1) && r.taken==1);
 }
 {Replay r;r.setup();r.run();assert(r.calls==1&&r.visits==1&&r.taken==1&&r.e.count==5);}
 for(unsigned mode=1;mode<=5;++mode){Replay r;r.setup();r.mode=mode;r.run();
  if(mode==1||mode==4||mode==5)assert(r.calls==1&&r.visits==1&&r.taken==1&&!r.d.txCount);
  else assert(!r.visits&&!r.taken&&r.d.txCount==1&&r.n.stopReason==4);
 }
 for(unsigned mode=0;mode<4;++mode){
  Replay r;r.setup();r.n.systemManaged=true;r.n.ticket.role=6;r.n.ticket.serial=1;
  r.n.ticket.mac=1;r.n.ticket.generation=5;r.n.ticket.dmaEpoch=1;r.e.ticket=r.n.ticket;
  r.failFirst=true;r.ringIdle=mode!=1;r.retirement=mode!=2;
  if(mode==3)r.mode=2;
  r.run();
  if(mode==0)assert(r.retriedFirstControl && r.retirements==1 && r.calls==2 && r.taken==1);
  if(mode==1)assert(!r.retriedFirstControl && !r.retirements && r.calls==1 && r.n.stopReason==4);
  if(mode==2)assert(!r.retriedFirstControl && r.retirements==1 && r.calls==1 && r.n.stopReason==4);
  if(mode==3)assert(r.retriedFirstControl && r.retirements==1 && r.calls==2 && r.n.stopReason==4);
 }
 for(unsigned limit=0;limit<3;++limit){Replay r;r.setup();
  if(limit==0)while(r.e.count<r.e.Capacity-1)r.event();
  if(limit==1)r.n.count=r.n.RecordCapacity-1;
  if(limit==2)while(r.e.count<r.e.Capacity-1){r.e.word(r.e.events[r.e.count++].add+8,4);}
  r.run();assert(r.calls==1&&r.visits==1&&r.taken==1&&!r.d.txCount);
 }
 {Replay r;r.setup();r.n.schedule.nextMif=r.n.schedule.nextPsf=r.now+2000000000ULL;r.run();assert(!r.calls&&r.visits==1&&r.taken==1);}
 {Replay r;r.setup();r.n.schedule.endNs=r.now+700000000;r.run();assert(!r.calls&&r.visits==1&&r.taken==1);}
 {Replay r;r.setup();r.n.schedule.endNs=r.now+2000000;r.run();assert(!r.calls&&!r.visits&&!r.taken);}
 {Replay r;r.setup();r.e.ticket.role=6;
  auto &visit=r.e.events[r.e.count-1];visit.phase=ItlP2p::ListenerTimeEvent::Running;
  visit.uidKnown=true;visit.uid=7;visit.starts=1;visit.startNs=r.now+200000000;
  r.e.word(visit.add+8,9);r.e.word(visit.add+28,16);
  r.run();assert(!r.calls&&r.taken==1);
 }
 for(unsigned failure=0;failure<2;++failure){Replay r;r.setup();if(failure)r.station=false;else r.current=false;r.run();assert(!r.calls&&!r.visits&&!r.taken);}
 puts("PASS actual shared arbitration: overdue control then real queued IPv6 claim, fresh post-wait time, unpublished miss/error handling; full diagnostic logs do not suppress data; no RF claim");
}
