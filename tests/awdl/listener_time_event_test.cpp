#include <cassert>
#include <cstring>
#include <cstdio>
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "coexistence-native-abi.hpp"
#pragma clang diagnostic pop
#include "ListenerTimeEvent.hpp"
using E=ItlP2p::ListenerTimeEvent;
using T=ItlP2p::SharedMacResources::Ticket;
static T ticket(){T t;t.serial=1;t.generation=6;t.dmaEpoch=9;t.separate=true;t.role=2;t.mac=1;t.phy=1;t.homePhy=0;t.tsf=1;t.binding=1;return t;}
static void response(uint8_t p[24],unsigned uid,unsigned slot=3,unsigned status=1){
 memset(p,0,24);E::word(p,20);p[4]=0x29;p[6]=uint8_t(slot);p[7]=9;
 E::word(p+8,status);E::word(p+12,9);E::word(p+16,uid);E::word(p+20,1);
}
static void notification(uint8_t p[24],unsigned uid,unsigned action,unsigned gp2=100000,unsigned status=1){
 memset(p,0,24);E::word(p,gp2);E::word(p+4,77);E::word(p+8,uid);E::word(p+12,1);E::word(p+16,action);E::word(p+20,status);
}
static bool finish(E &e,uint8_t p[24],unsigned slot=3){
 e.beginCommand(0x29,9,slot);e.reply(0x29,9,slot,6,9,p,24);
 return e.finish(0,reinterpret_cast<iwm_rx_packet*>(p),24,6,9);
}
static void rollingHistory(){
 E e;auto t=ticket();t.role=6;assert(e.reset(t));e.nativeData=true;e.frameUid[0]=1234;
 uint8_t reply[24],n[24];const uint32_t base=0xffff0000u;
 for(unsigned i=0;i<300;++i){
  const uint64_t now=1000000ULL*(i+1);const auto uid=100+i%2;
  const uint32_t floor=base+i*1000-1;
  if(e.count==E::Capacity){
   auto stale=t;++stale.dmaEpoch;
   assert(!e.reuseHistory(stale,true)&&!e.reuseHistory(t,false));
   e.flushThread=123;assert(!e.reuseHistory(t,true));e.flushThread=0;
   e.physicalStops=1;assert(!e.reuseHistory(t,true));e.physicalStops=0;
   assert(e.reuseHistory(t,true)&&e.count==E::Capacity-1);
  }
  assert(!e.beginAdd(t,123,now,i%2)); // Native ADD must carry a real device-clock floor.
  assert(e.beginAdd(t,123,now,i%2,&floor,false,i%4==0));assert(!e.reuseHistory(t,true));
  notification(n,uid,2,floor);assert(!e.notify(n,24,6,9,now+1));
  notification(n,uid,1,floor+1);assert(!e.notify(n,24,6,9,now-1));
  if(i>=32){ // UID reused after leaving the log: old IRQ must not attach to the new owner.
   notification(n,uid,1,base+(i-32)*1000);assert(!e.notify(n,24,6,9,now+1));
   notification(n,uid,2,base+(i-32)*1000+100);assert(!e.notify(n,24,6,9,now+2));
  }
  notification(n,999,1,floor+1);assert(e.notify(n,24,6,9,now+3)); // Unknown early UID is not the ADD response's owner.
  notification(n,uid,i%2?0x11:1,base+i*1000);assert(e.notify(n,24,6,9,now+10,7));
  response(reply,uid);E::word(reply+12,i%2?4:9);assert(finish(e,reply));
  const auto index=e.count-1;assert(e.events[index].starts==1&&e.events[index].phase==E::Running);
  assert(!e.reuseHistory(t,true));
  assert(!e.runningControlTx());
  if(i%2==0){
   const unsigned duration=(i%4==0?E::BulkTxTu:E::DurationTu)*1024;
   const uint32_t lastUs=base+i*1000+duration-1;
   assert(e.inDedicatedTxGrant(lastUs) && !e.mayTransmit(t,lastUs,false));
   assert(!e.inDedicatedTxGrant(lastUs+1));
  }else assert(!e.inDedicatedTxGrant(base+i*1000));
  if(i%4==0)e.frameSubmitted(uid,now+11,false);
  assert(e.runningControlTx()==(i%4==0));
  e.events[index].uploadChecked=true;
  e.events[index].uploadEligible=(i%8==0);
  e.events[index].uploadPeerPresent=(i%4==0);
  e.events[index].uploadCommonOpen=(i%8==0);
  if(i>=32){notification(n,uid,2,base+(i-32)*1000+100);assert(!e.notify(n,24,6,9,now+20));assert(e.blocked());}
  notification(n,uid,i%2?0x22:2,base+i*1000+100);assert(e.notify(n,24,6,9,now+100,5));
  assert(!e.blocked()&&e.events[index].ends==1&&e.frameUid[0]==1234);
  const uint32_t oldClock=base+i*1000+99,freshClock=base+i*1000+101;
  assert(!e.beginAdd(t,123,now+101,false,&oldClock));
  assert(!e.beginAdd(t,123,now+99,false,&freshClock));
 }
 const auto totals=e.windowUsage();
 assert(totals.visits==150 && totals.backlogged==150 && totals.windowNs==150*90 && totals.busyNs==0);
 assert(totals.controlUploadChecked==75 && totals.controlUploadEligible==38);
 assert(totals.bulkVisits==75 && totals.controlOnly==75);
 assert(totals.emptyUploadChecked==150 && totals.emptyUploadPeerPresent==75 && totals.emptyUploadCommonOpen==38);
 assert(totals.emptyVisits==150 && totals.endDepthSum==150*5 && totals.idleTailNs==totals.windowNs);
 assert(e.count==16&&e.historyDropped==284&&e.transmitLimit()==0);
 assert(e.reset(t)&&!e.historyDropped&&!e.retiredThroughNs&&!e.nativeData);
 assert(e.windowUsage().visits==0);
 // Unknown event ownership cannot be hidden by rotating diagnostics.
 e.nativeData=true;e.count=16;e.events[15].phase=E::Ended;e.events[0].phase=E::Uncertain;
 assert(!e.reuseHistory(t,true));e.events[0].phase=E::Ended;assert(!e.reuseHistory(t,true));
 puts("PASS 300 actual ADD/early START/END cycles; mixed RX/TX, GP2 wrap, UID reuse every 2 events, per-request old IRQ fence and foreign early UID, DMA/flush/stop/ticket refusal, bootstrap witness UID retention");
}
int main(){
 {E lease;auto t=ticket();t.role=6;uint32_t gp2=1234;assert(lease.reset(t));
  assert(!lease.beginAdd(t,123,1000,false,&gp2,false,true));
  lease.nativeData=true;assert(!lease.beginAdd(t,123,1000,true,&gp2,false,true));
  assert(lease.beginAdd(t,123,1000,false,&gp2,false,true));auto &event=lease.events[0];
  assert(E::read(event.add+16)==16 && E::read(event.add+28)==32);
  iwm_host_cmd cmd={};cmd.id=E::Command;cmd.flags=IWM_CMD_WANT_RESP;cmd.data[0]=event.add;cmd.len[0]=36;
  assert(lease.permits(&cmd,t,123));
  E::word(event.add+28,33);assert(!lease.permits(&cmd,t,123));E::word(event.add+28,32);
  uint8_t reply[24],note[24];response(reply,42);assert(finish(lease,reply));
  notification(note,42,1,gp2+1);assert(lease.notify(note,24,6,9,1001));
  assert(lease.mayTransmit(t,gp2+20000,false,4000) && !lease.mayTransmit(t,gp2+26000,false,4000));
  assert(lease.completionInWindow(1001+31000000,false) && !lease.completionInWindow(1001+32768000,false));
  notification(note,42,2,gp2+22000);assert(lease.notify(note,24,6,9,22001001));
  assert(!lease.mayTransmit(t,gp2+22500,false));
 }

 rollingHistory();
 {E lease;auto t=ticket();t.role=6;assert(lease.reset(t));uint32_t floor=100;
  assert(!lease.beginAdd(t,123,1000,true,&floor,true));
  lease.nativeData=true;assert(!lease.beginAdd(t,123,1000,false,&floor,true));
  assert(lease.beginAdd(t,123,1000,true,&floor,true));auto &e=lease.events[0];
  assert(E::read(e.add+8)==4 && E::read(e.add+16)==E::DataReceiveTu && E::read(e.add+28)==E::DataReceiveTu);
  iwm_host_cmd cmd={};cmd.id=E::Command;cmd.flags=IWM_CMD_WANT_RESP;cmd.data[0]=e.add;cmd.len[0]=36;
  assert(lease.permits(&cmd,t,123));E::word(e.add+16,64);assert(!lease.permits(&cmd,t,123));E::word(e.add+16,E::DataReceiveTu);
  uint8_t reply[24],irq[24];response(reply,55);E::word(reply+12,4);assert(finish(lease,reply));
  notification(irq,55,0x11,101);assert(lease.notify(irq,24,6,9,1001));
  assert(lease.mayTransmit(t,102,false) && !lease.eventSubmissionCurrent(55,2));
  assert(!lease.mayTransmit(t,101+E::DataReceiveTu*1024-E::GuardUs,false));
  assert(!lease.noteReceive(t,101+E::DataReceiveTu*1024,1002));
  assert(!lease.completionInWindow(1001+E::DataReceiveTu*1024000ULL,false));
  notification(irq,55,0x20,400);assert(lease.notify(irq,24,6,9,1300));
  assert(lease.blocked() && !lease.beginAdd(t,123,1301,false,&floor));
  notification(irq,55,2,500);assert(lease.notify(irq,24,6,9,1400));assert(!lease.blocked());
 }
 {E replay;auto t=ticket();t.generation=5;t.dmaEpoch=6;t.role=6;assert(replay.reset(t));
  const uint8_t reply[24]={20,0,0,56,41,0,166,0,0,0,0,0,9,0,0,0,4,0,0,0,1,0,0,0};
  const uint8_t failed[24]={24,139,224,57,228,8,0,0,4,0,0,0,1,0,0,0,1,0,0,0,0,0,0,0};
  const uint8_t ended[24]={121,3,225,57,228,8,0,0,4,0,0,0,1,0,0,0,2,0,0,0,0,0,0,0};
  assert(replay.beginAdd(t,123,988894511838ULL));
  replay.beginCommand(0x29,0,166);replay.reply(0x29,0,166,5,6,reply,24);
  assert(replay.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),24,5,6));
  assert(replay.notify(failed,24,5,6,988895320714ULL));replay.events[0].startWaitReason=5;
  assert(!replay.retiredStartRefusal() && !replay.mayTransmit(t,E::read(failed),false));
  assert(replay.notify(ended,24,5,6,988926156089ULL));assert(replay.retiredStartRefusal());
  auto &event=replay.events[0];
  event.starts=1;assert(!replay.retiredStartRefusal());event.starts=0;
  event.notificationDropped=1;assert(!replay.retiredStartRefusal());event.notificationDropped=0;
  event.fragmentFaults=1;assert(!replay.retiredStartRefusal());event.fragmentFaults=0;
  event.unexpectedFragments=1;assert(!replay.retiredStartRefusal());event.unexpectedFragments=0;
  event.addReceipt.error=5;assert(!replay.retiredStartRefusal());event.addReceipt.error=0;
  event.removeReceipt.slot=0;assert(!replay.retiredStartRefusal());event.removeReceipt.slot=ItlP2p::Invalid;
  E::word(event.notifications[1]+8,event.uid+1);assert(!replay.retiredStartRefusal());E::word(event.notifications[1]+8,event.uid);
  event.notificationCount=1;assert(!replay.retiredStartRefusal());event.notificationCount=2;
  E::word(event.notifications[0]+20,1);assert(!replay.retiredStartRefusal());E::word(event.notifications[0]+20,0);
  event.startWaitReason=6;assert(!replay.retiredStartRefusal());event.startWaitReason=5;
  ++replay.physicalStops;assert(!replay.retiredStartRefusal());--replay.physicalStops;assert(replay.retiredStartRefusal());
 } // Actual C36 ordinary refusal.
 {E replay;auto t=ticket();t.generation=5;t.dmaEpoch=6;t.role=6;assert(replay.reset(t));
  const uint8_t reply[24]={20,0,0,56,41,0,31,0,0,0,0,0,9,0,0,0,4,12,0,0,1,0,0,0};
  const uint8_t failed[24]={174,77,144,61,122,9,0,0,4,12,0,0,1,0,0,0,1,0,0,0,0,0,0,0};
  const uint8_t ended[24]={121,195,144,61,122,9,0,0,4,12,0,0,1,0,0,0,2,0,0,0,0,0,0,0};
  assert(replay.beginAdd(t,123,1050744743870ULL));
  replay.beginCommand(0x29,0,31);replay.reply(0x29,0,31,5,6,reply,24);
  assert(replay.finish(0,reinterpret_cast<const iwm_rx_packet*>(reply),24,5,6));
  assert(replay.notify(failed,24,5,6,1050745578412ULL));replay.events[0].startWaitReason=5;
  assert(!replay.retiredStartRefusal() && !replay.mayTransmit(t,E::read(failed),false));
  assert(replay.notify(ended,24,5,6,1050775810119ULL));assert(replay.retiredStartRefusal());
  auto &event=replay.events[0];
  event.starts=1;assert(!replay.retiredStartRefusal());event.starts=0;
  event.notificationDropped=1;assert(!replay.retiredStartRefusal());event.notificationDropped=0;
  event.fragmentFaults=1;assert(!replay.retiredStartRefusal());event.fragmentFaults=0;
  event.unexpectedFragments=1;assert(!replay.retiredStartRefusal());event.unexpectedFragments=0;
  event.addReceipt.error=5;assert(!replay.retiredStartRefusal());event.addReceipt.error=0;
  event.removeReceipt.slot=0;assert(!replay.retiredStartRefusal());event.removeReceipt.slot=ItlP2p::Invalid;
  E::word(event.notifications[1]+8,event.uid+1);assert(!replay.retiredStartRefusal());E::word(event.notifications[1]+8,event.uid);
  event.notificationCount=1;assert(!replay.retiredStartRefusal());event.notificationCount=2;
  E::word(event.notifications[0]+20,1);assert(!replay.retiredStartRefusal());E::word(event.notifications[0]+20,0);
  event.startWaitReason=6;assert(!replay.retiredStartRefusal());event.startWaitReason=5;
  ++replay.physicalStops;assert(!replay.retiredStartRefusal());--replay.physicalStops;assert(replay.retiredStartRefusal());
 } // Actual C36 paired refusal.

 {E reuse;auto t=ticket();assert(reuse.reset(t));reuse.events[0].phase=E::Ended;reuse.count=1;reuse.physicalStops=3;reuse.frameUid[0]=99;
  reuse.events[1].addReceipt.slot=17;reuse.events[2].removeReceipt.queue=18;reuse.events[3].witnesses=7;reuse.events[3].uidKnown=1;
  assert(reuse.reset(reuse.ticket));assert(reuse.same(t)&&!reuse.count&&!reuse.physicalStops&&!reuse.frameUid[0]);
  for(const auto &e:reuse.events)assert(e.phase==E::Idle&&e.addReceipt.slot==ItlP2p::Invalid&&e.removeReceipt.queue==ItlP2p::Invalid&&e.flushReceipt.slot==ItlP2p::Invalid&&!e.witnesses&&!e.uidKnown);
 }

 {E fragmented;auto t=ticket();t.role=6;uint8_t n[24],reply[24];
  assert(fragmented.reset(t) && fragmented.beginAdd(t,123,1000,true));
  response(reply,2563,206,0);E::word(reply+12,4);assert(finish(fragmented,reply,206));
  notification(n,2563,0x11,0x168a078e);assert(fragmented.notify(n,24,6,9,2000));
  assert(fragmented.events[0].starts==1 && fragmented.events[0].phase==E::Running);
  assert(!fragmented.mayTransmit(t,0x168a078f));
  notification(n,2563,0x20);assert(fragmented.notify(n,24,6,9,2100) && fragmented.blocked());
  notification(n,2563,0x10);assert(fragmented.notify(n,24,6,9,2200) && fragmented.events[0].starts==1);
  notification(n,2563,0x22,0x168bfef3);assert(fragmented.notify(n,24,6,9,3000));
  assert(fragmented.events[0].ends==1 && !fragmented.blocked());}
 {E early;auto t=ticket();t.role=6;uint8_t n[24],reply[24];
  assert(early.reset(t) && early.beginAdd(t,123,1000,true));notification(n,902,0x11);
  assert(early.notify(n,24,6,9,1100));response(reply,902);E::word(reply+12,4);assert(finish(early,reply));
  assert(early.events[0].fragmentSerial==1 && early.noteReceive(t,100001,1200) && early.mayTransmit(t,100002));
  notification(n,902,0x22,101000);assert(early.notify(n,24,6,9,1300) && !early.blocked());}
 {E live;auto t=ticket();t.role=6;uint8_t n[24],reply[24];
  assert(live.reset(t) && live.beginAdd(t,123,1000,true));response(reply,901);E::word(reply+12,4);assert(finish(live,reply));
  notification(n,901,0x11,0xffff0000);assert(live.notify(n,24,6,9,2000));assert(!live.mayTransmit(t,0xffff0001));
  auto stale=t;++stale.serial;assert(!live.noteReceive(stale,0xffff0010,2100));
  assert(!live.noteReceive(t,0xfffeffff,2100));assert(live.noteReceive(t,0xffff0010,2100));
  assert(live.mayTransmit(t,0x10) && !live.mayTransmit(t,0x10000));
  auto &event=live.events[0];event.admissionStage=5;event.admissionBeforeNs=3000;
  assert(!live.beginFlush(t,123,2002999));assert(!live.beginFlush(t,123,2003000));assert(live.beginFlush(t,123,event.startNs+128*1024000ULL));assert(event.flushReason==4 && event.phase==E::Running);
  live.beginCommand(0x1e,9,4);uint8_t ack[8]={};E::word(ack,4);ack[4]=0x1e;ack[6]=4;ack[7]=9;
  live.reply(0x1e,9,4,6,9,ack,8);assert(live.finishFlush(0,6,9) && live.blocked()); // ACK is not END or DMA retirement.
  notification(n,901,2,0x10000);assert(live.notify(n,24,6,9,2100000) && !live.blocked());
 }
 {E fragmentOnly;auto t=ticket();uint8_t n[24],reply[24];assert(fragmentOnly.reset(t) && fragmentOnly.beginAdd(t,123,1000));
  response(reply,91);assert(finish(fragmentOnly,reply));notification(n,91,0x10);
  assert(fragmentOnly.notify(n,24,6,9,1100) && !fragmentOnly.mayTransmit(t,100001));
  notification(n,91,0x20);assert(fragmentOnly.notify(n,24,6,9,1200) && fragmentOnly.blocked());
  notification(n,91,0x41);assert(!fragmentOnly.notify(n,24,6,9,1300) && !fragmentOnly.mayTransmit(t,100001));}
 {E overflow;auto t=ticket();uint8_t n[24],reply[24];assert(overflow.reset(t) && overflow.beginAdd(t,123,1000));
  for(unsigned i=0;i<E::NotificationCapacity;++i){notification(n,90,1,100000+i);assert(overflow.notify(n,24,6,9,1100+i));}
  notification(n,90,1,200000);assert(!overflow.notify(n,24,6,9,1200) && overflow.events[0].phase==E::Uncertain);
  response(reply,90);assert(!finish(overflow,reply));
  assert(overflow.events[0].phase==E::Uncertain && overflow.blocks(t) && !overflow.mayTransmit(t,100001));
  notification(n,0,2,300000);assert(!overflow.notify(n,24,6,9,1400) && overflow.blocks(t));}
 {ItlP2p::ListenerTimeEvent e;e.count=1;e.events[0].starts=1;e.events[0].startNs=1000;ItlP2p::ListenerTimeEvent::word(e.events[0].add+8,9);
  E::word(e.events[0].add+28,16);
  assert(e.completionInWindow(1000));assert(!e.completionInWindow(999));
  assert(!e.completionInWindow(1000+16*1024*1000ULL));
  e.events[0].failures=1;assert(!e.completionInWindow(1000));}

 static_assert(sizeof(iwm_time_event_cmd)==36 && sizeof(iwm_time_event_resp)==16 && sizeof(iwm_time_event_notif)==24,"native ABI");
 static_assert(IWM_TIME_EVENT_CMD==E::Command && IWM_TE_P2P_CLIENT_ASSOC==9 && IWM_T2_V2_START_IMMEDIATELY==0x800,"native constants");
 {E mixed;auto t=ticket();t.role=6;assert(mixed.reset(t));uint8_t reply[24],n[24];
  for(unsigned i=0;i<E::Capacity;++i){const bool rx=i%2==0;assert(mixed.beginAdd(t,123,1000+i,rx));
   response(reply,100+i);E::word(reply+12,rx?4:9);assert(finish(mixed,reply));
   notification(n,100+i,1,100000);assert(mixed.notify(n,24,6,9,2000+i));
   if(!rx)assert(mixed.eventSubmissionCurrent(100+i,2));
   notification(n,100+i,2,240000);assert(mixed.notify(n,24,6,9,3000+i));}
  assert(!mixed.beginAdd(t,123,5000,true) && !mixed.beginAdd(t,123,5000));
 }
 const T t=ticket();E e;uint8_t reply[24],n[24];
 for(unsigned native=0;native<2;++native){auto t6=t;t6.role=6;E budget;assert(budget.reset(t6));budget.nativeData=native;
  const auto limit=native?E::Capacity:E::TransmitBudget;assert(budget.transmitLimit()==(native?0:E::TransmitBudget));
  for(unsigned i=0;i<limit;++i){const uint32_t gp2=i*1000000+99999;const uint64_t now=1000000ULL*(i+1);
   assert(budget.beginAdd(t6,123,now,false,native?&gp2:nullptr));response(reply,500+i);assert(finish(budget,reply));
   notification(n,500+i,1,gp2+1);assert(budget.notify(n,24,6,9,now+1));
   notification(n,500+i,2,gp2+140001);assert(budget.notify(n,24,6,9,now+2));}
  assert(!budget.beginAdd(t6,123,5000));assert(budget.reset(t6)&&!budget.nativeData&&budget.transmitLimit()==E::TransmitBudget);
 }
 {auto t6=t;t6.role=6;E budget;assert(budget.reset(t6));
  for(unsigned i=0;i<E::Capacity;++i){assert(budget.beginAdd(t6,123,1000+i,i<E::ReceiveBudget));
   iwm_host_cmd command={};command.id=0x29;command.flags=IWM_CMD_WANT_RESP;command.data[0]=budget.events[i].add;command.len[0]=36;
   assert(budget.permits(&command,t6,123));
   if(i<E::ReceiveBudget){auto &wire=budget.events[i].add;assert(wire[33]==2 && E::read(wire+16)==64);
    wire[33]=3;assert(!budget.permits(&command,t6,123));wire[33]=2;
    E::word(wire+28,129);assert(!budget.permits(&command,t6,123));E::word(wire+28,128);}
   response(reply,100+i);E::word(reply+12,i<E::ReceiveBudget?4:9);assert(finish(budget,reply));
   notification(n,100+i,1,100000);assert(budget.notify(n,24,6,9,2000+i));
   assert(budget.mayTransmit(t6,100001)==(i>=E::ReceiveBudget));
   notification(n,100+i,2,240000);assert(budget.notify(n,24,6,9,3000+i));}
  E removed;assert(removed.reset(t6));assert(removed.beginAdd(t6,123,1000,true));
  response(reply,220);E::word(reply+12,4);assert(finish(removed,reply));
  notification(n,220,1,100000);assert(removed.notify(n,24,6,9,2000));
  assert(removed.beginRemove(t6,123));response(reply,220);E::word(reply+12,0xffffffff);
  assert(finish(removed,reply) && removed.blocked()); // REMOVE sentinel is not END/DMA proof.
  notification(n,220,2,120000);assert(removed.notify(n,24,6,9,3000));assert(!removed.blocked());
  assert(!budget.beginAdd(t6,123,5000) && !budget.beginAdd(t6,123,5000,true));
  E wrong;assert(wrong.reset(t));assert(!wrong.beginAdd(t,123,1000,true));
 }
assert(e.reset(t));assert(e.beginAdd(t,123,1000));
 const auto &add=e.events[0].add;
 assert(E::read(add)==1 && E::read(add+4)==1 && E::read(add+8)==9 && !E::read(add+12));
 assert(E::read(add+16)==16 && !E::read(add+20) && E::read(add+24)==1 && E::read(add+28)==16);
 assert(add[32]==1 && add[33]==0 && add[34]==3 && add[35]==8);
 iwm_host_cmd cmd={};cmd.id=0x29;cmd.flags=IWM_CMD_WANT_RESP;cmd.data[0]=add;cmd.len[0]=36;
 assert(e.permits(&cmd,t,123) && !e.permits(&cmd,t,124));auto other=t;++other.serial;assert(!e.permits(&cmd,other,123));
 ++cmd.len[0];assert(!e.permits(&cmd,t,123));--cmd.len[0];
 assert(e.blocks(t) && !e.reset(t) && !e.mayTransmit(t,100000));
 response(reply,42);assert(finish(e,reply));assert(e.events[0].phase==E::AwaitStart && !e.mayTransmit(t,100000));
 notification(n,42,1);assert(!e.notify(n,24,7,9,1100) && !e.notify(n,24,6,10,1100));
 n[12]=0;assert(!e.notify(n,24,6,9,1100));n[12]=1;
 assert(e.notify(n,24,6,9,1200));assert(e.mayTransmit(t,100000));
 assert(!e.mayTransmit(t,99999) && e.mayTransmit(t,112383) && !e.mayTransmit(t,112384));
 assert(!e.mayTransmit(t,116384) && e.blocks(t));
 assert(e.beginRemove(t,123));response(reply,42,4);assert(finish(e,reply,4));
 assert(e.blocks(t) && !e.mayTransmit(t,100001));
 notification(n,42,2,116384);assert(e.notify(n,24,6,9,2000) && !e.blocks(t));
 notification(n,42,1);assert(!e.notify(n,24,6,9,2100) && !e.mayTransmit(t,100000));
 assert(e.beginAdd(t,123,3000));notification(n,42,2);assert(!e.notify(n,24,6,9,3100));
 response(reply,43);notification(n,43,1,200000);assert(e.notify(n,24,6,9,3200));
 assert(finish(e,reply));assert(e.mayTransmit(t,200001) && e.events[1].startNs==3200);
 notification(n,43,2,216384);assert(e.notify(n,24,6,9,3300));
 assert(e.beginAdd(t,123,4000));response(reply,44);assert(finish(e,reply));
 notification(n,44,1,300000,0);assert(e.notify(n,24,6,9,4100));assert(!e.mayTransmit(t,300000) && e.blocks(t));
 notification(n,44,2,300001,0);assert(e.notify(n,24,6,9,4200) && !e.blocks(t));
 assert(e.beginAdd(t,123,5000));notification(n,45,1,400000);assert(e.notify(n,24,6,9,5100));
 notification(n,45,2,416384);assert(e.notify(n,24,6,9,5200));response(reply,45);assert(finish(e,reply));
 assert(!e.blocks(t) && !e.mayTransmit(t,400000));
 for(unsigned fault=0;fault<8;++fault){
  E bad;assert(bad.reset(t) && bad.beginAdd(t,123,1000));response(reply,50);bad.beginCommand(0x29,9,3);
  switch(fault){case 0:reply[5]=1;break;case 1:reply[6]=4;break;case 2:reply[7]=8;break;
   case 3:E::word(reply+20,0);break;case 4:E::word(reply+12,4);break;default:break;}
  bad.reply(0x29,9,3,6,9,reply,24);if(fault==5)bad.reply(0x29,9,3,6,9,reply,24);
  assert(!bad.finish(fault==6?5:0,reinterpret_cast<iwm_rx_packet*>(reply),24,fault==7?7:6,9));
  assert(bad.blocks(t) && !bad.mayTransmit(t,100000));bad.hardwareStopped(9);assert(bad.blocks(t));
  bad.hardwareStopped(10);assert(!bad.blocks(t) && bad.physicalStops==1);
 }
 E refused;assert(refused.reset(t) && refused.beginAdd(t,123,1000));response(reply,60,3,2);
 assert(!finish(refused,reply) && !refused.blocks(t));
 E zero;assert(zero.reset(t) && zero.beginAdd(t,123,1000));response(reply,61,3,0);
 assert(finish(zero,reply) && !zero.mayTransmit(t,100000) && zero.blocks(t));
 notification(n,61,1);assert(zero.notify(n,24,6,9,1100) && zero.mayTransmit(t,100000));
 notification(n,61,2);assert(zero.notify(n,24,6,9,1200) && !zero.blocks(t));
 E reuse;assert(reuse.reset(t) && reuse.beginAdd(t,123,1000));response(reply,70);assert(finish(reuse,reply));
 notification(n,70,2);assert(reuse.notify(n,24,6,9,2000));assert(reuse.beginAdd(t,123,3000));response(reply,70);
 assert(!finish(reuse,reply) && reuse.blocks(t));
 E flushed;assert(flushed.reset(t) && flushed.beginAdd(t,123,1000));response(reply,80);assert(finish(flushed,reply));
 notification(n,80,2);assert(flushed.notify(n,24,6,9,2000));
 assert(!flushed.beginFlush(t,123));flushed.events[0].endWhilePending=1;assert(flushed.beginFlush(t,123));
 iwm_host_cmd flush={};flush.id=0x1e;flush.data[0]=flushed.events[0].flush;flush.len[0]=8;
 assert(flushed.permitsFlush(&flush,t,123) && !flushed.permitsFlush(&flush,t,124));
 assert(E::read(flushed.events[0].flush)==4 && flushed.events[0].flush[4]==2);
 assert(flushed.blocked() && !flushed.reset(t));flushed.beginCommand(0x1e,9,4);
 uint8_t ack[8]={};E::word(ack,4);ack[4]=0x1e;ack[6]=4;ack[7]=9;
 flushed.reply(0x1e,9,4,6,9,ack,8);assert(flushed.finishFlush(0,6,9) && !flushed.blocked());
 assert(!flushed.beginFlush(t,123)); // No repeated flush and no DMA reclamation API.
 E peerFlush;assert(peerFlush.reset(t) && peerFlush.beginAdd(t,123,1000));
 response(reply,81);assert(finish(peerFlush,reply));notification(n,81,2);
 assert(peerFlush.notify(n,24,6,9,2000));peerFlush.events[0].endWhilePending=1;
 assert(!peerFlush.beginFlush(t,123,0,0,10));assert(peerFlush.beginFlush(t,123,0,0,18));
 flush.data[0]=peerFlush.events[0].flush;assert(E::read(peerFlush.events[0].flush)==(1u<<18) && peerFlush.permitsFlush(&flush,t,123));
 flush.data[0]=flushed.events[0].flush;assert(!peerFlush.permitsFlush(&flush,t,123));
 E ambiguous;assert(ambiguous.reset(t) && ambiguous.beginAdd(t,123,1000));response(reply,81);assert(finish(ambiguous,reply));
 notification(n,81,2);assert(ambiguous.notify(n,24,6,9,2000));ambiguous.events[0].endWhilePending=1;
 assert(ambiguous.beginFlush(t,123));ambiguous.beginCommand(0x1e,9,4);
 assert(!ambiguous.finishFlush(5,6,9) && ambiguous.blocked() && !ambiguous.reset(t));
 ambiguous.hardwareStopped(10);assert(!ambiguous.blocked());
 printf("PASS native event wire/command scope, start-only TX gate, 4ms guard, early/late/stale notifications, refusal/cancel/END and physical-stop quarantine; lease_size=%zu\n",sizeof(E));
}
