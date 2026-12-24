#include <cassert>
#include <cstdio>
#include <cstring>
#include "coexistence-native-abi.hpp"
#include "SharedNativeDiscovery.hpp"
#include "fixtures/c46_drained_tail.hpp"
using N=ItlAwdl::SharedNativeDiscovery;using E=ItlP2p::ListenerTimeEvent;using T=ItlP2p::SharedManagementTx;
static void setup(N &n,E &l,T &r){
 n.ticket.serial=5;n.ticket.generation=5;n.ticket.dmaEpoch=6;n.ticket.role=6;n.ticket.mac=n.ticket.phy=n.ticket.binding=n.ticket.tsf=1;n.ticket.separate=true;
 l.ticket=n.ticket;l.count=1;auto &e=l.events[0];memcpy(e.add,add,sizeof(add));memcpy(e.flush,flush,sizeof(flush));
 e.phase=E::Ended;e.uidKnown=1;e.uid=5893;e.starts=e.ends=1;e.startNs=489520583188ULL;e.endNs=489532783941ULL;
 e.endWhilePending=e.flushAttempted=e.flushReason=1;e.flushReceipt.queue=0;e.flushReceipt.slot=49;e.flushReceipt.replies=1;e.flushReceipt.bytes=8;memcpy(e.flushReceipt.packet,ack,8);
 r.owner.attempted=true;r.owner.phase=ItlAwdl::AuxTxPhase::Completed;r.owner.generation=5;r.owner.queue=2;r.owner.index=47;
 r.dma=6;r.serial=5;r.reclaimed=r.replies=1;r.error=131;r.status=0x8e;r.frameControl=8;r.frameBytes=124;
 r.residencyUid=5893;r.residencyEventScope=2;r.residencyRevoked=1;r.residencyReceiveRequired=0;
 r.submittedNs=489532720777ULL;r.flushSubmittedNs=489532801675ULL;r.completedNs=489533129986ULL;
 r.responseBytes=sizeof(response);memcpy(r.response,response,sizeof(response));
}
static void aggregateEnd(){
 using Tail=N::Tail;
 N n;E l;T r;setup(n,l,r);auto &e=l.events[0];
 r.owner.queue=19;E::word(e.flush,1u<<19);
 r.baRetired=true;r.responseBytes=sizeof(iwm_rx_packet)+sizeof(iwm_ba_notif);
 r.status=IWM_TX_STATUS_SUCCESS;r.baAcknowledged=true;
 // The BA can race the host flush. Its bitmap, not the flush ACK, decides delivery.
 r.completedNs=e.endNs+1;assert(r.completedNs<r.flushSubmittedNs);
 assert(n.aggregateTail(l,r)==Tail::Acked);
 r.baAcknowledged=false;assert(n.aggregateTail(l,r)==Tail::Retry);
 r.baRetired=false;r.prefixRetired=true;assert(n.aggregateTail(l,r)==Tail::Retry);
 r.prefixRetired=false;r.responseBytes=sizeof(response);memcpy(r.response,response,sizeof(response));
 auto packet=reinterpret_cast<iwm_rx_packet*>(r.response);packet->hdr.qid=19;
 auto tx=reinterpret_cast<iwm_tx_resp*>(packet->data);
 r.qosSequence=r.owner.index;tx->seq_ctl=htole16(r.qosSequence<<4);tx->ra_tid=0x50;
 tx->frame_ctrl=htole16(0x88);tx->byte_cnt=htole16(r.frameBytes+2);
 E::word(packet->data+sizeof(*tx)+sizeof(iwm_agg_tx_status),r.qosSequence+1);
 tx->status[0].status=htole16(r.status);
 assert(n.aggregateTail(l,r)==Tail::Acked);
 r.status=0x8e;tx->status[0].status=htole16(r.status);
 assert(n.aggregateTail(l,r)==Tail::Retry);
 for(unsigned fault=0;fault<10;++fault){
  auto v=r;
  switch(fault){
   case 0:v.owner.pending=true;break;case 1:v.dma++;break;
   case 2:v.residencyUid++;break;case 3:v.reclaimed=0;break;
   case 4:v.completedNs=e.endNs-1;break;case 5:v.submittedNs=e.endNs;break;
   case 6:v.response[6]++;break;case 7:v.flushSubmittedNs=0;break;
   case 8:v.owner.queue=18;break;case 9:v.serial++;break;
  }
  assert(n.aggregateTail(l,v)==Tail::Unknown);
 }
 E::word(e.flush,4);assert(n.aggregateTail(l,r)==Tail::Unknown);
 E::word(e.flush,1u<<19);e.flushReceipt.replies=0;assert(n.aggregateTail(l,r)==Tail::Unknown);
 e.flushAttempted=e.flushReason=0;r.flushSubmittedNs=0;
 assert(n.aggregateTail(l,r)==Tail::Retry);
 r.owner.pending=true;assert(n.aggregateTail(l,r)==Tail::Unknown);
 r.owner.pending=false;
 // C247: an owned queue-19 success is observed outside the residency.
 // END can precede classification without an END-while-pending or a flush.
 e.endWhilePending=0;
 r.status=IWM_TX_STATUS_SUCCESS;tx->status[0].status=htole16(r.status);
 assert(n.aggregateTail(l,r)==Tail::Acked && !n.lateTxSuccess(l,r));
 r.prefixRetired=true;
 assert(n.aggregateTail(l,r)==Tail::Retry); // The same cumulative status cannot ACK the prefix.
 r.prefixRetired=false;
 r.residencyUid++;assert(n.aggregateTail(l,r)==Tail::Unknown);--r.residencyUid;
 r.owner.pending=true;assert(n.aggregateTail(l,r)==Tail::Unknown);r.owner.pending=false;
 e.flushAttempted=1;assert(n.aggregateTail(l,r)==Tail::Unknown);e.flushAttempted=0;
 e.phase=E::Running;e.ends=0;
 r.residencyRevoked=false;r.completedNs=e.startNs+E::read(e.add+28)*1024000ULL;
 assert(n.aggregateTail(l,r)==Tail::Acked);
 --r.completedNs;assert(n.aggregateTail(l,r)==Tail::Unknown);
 // Both C225 failures ended around request+16.4ms, well before START+16.4ms.
 e.phase=E::Running;e.requestClockKnown=1;e.requestGp2=0xfffff000u;e.startGp2=e.requestGp2+4800;
 E::word(e.add+28,16);
 assert(l.aggregateFits(n.ticket,e.requestGp2+8300,8000));
 assert(!l.aggregateFits(n.ticket,e.requestGp2+8400,8000));
 assert(l.aggregateFits(n.ticket,e.requestGp2+8400,4000));
 auto refill=[&](unsigned sinceRequest,unsigned peerUs){
  return l.refillLifetime(n.ticket,e.requestGp2+sinceRequest,peerUs,4000,2000);
 };
 assert(refill(8300,8000)==4000 && refill(8400,8000)==2000);
 assert(refill(8300,6000)==2000 && !refill(8300,5999));
 assert(!refill(10400,9000));
 // C246 late START leaves time for one short MPDU without a group.
 e.ends=0;e.startGp2=e.requestGp2+15100;
 assert(l.singleTxOnly(n.ticket,e.startGp2,8000,2000,4000));
 assert(!l.singleTxOnly(n.ticket,e.startGp2+10400,8000,2000,4000));
 e.startGp2=e.requestGp2+4800;
 assert(!l.singleTxOnly(n.ticket,e.startGp2,8000,2000,4000));
 assert(l.singleTxOnly(n.ticket,e.startGp2,2500,2000,4000));
 assert(!l.singleTxOnly(n.ticket,e.startGp2,1999,2000,4000));
 assert(l.singleTxOnly(n.ticket,e.requestGp2+13000,8000,2000,4000));
 e.requestClockKnown=0;
 assert(!l.singleTxOnly(n.ticket,e.requestGp2+15100,8000,2000,4000));assert(!refill(8300,9000));assert(!l.aggregateFits(n.ticket,e.startGp2,4000));
}
int main(){
 aggregateEnd();
 // Replay the C77 host timestamps and the actual 0x201 firmware response.
 const uint8_t reply[]={0x30,0x0,0x0,0x20,0x1c,0x0,0xa4,0x2,0x1,0x4,0x0,0x0,0xd,0x80,0x0,0x0,0xd0,0x6,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0xa4,0x20,0x30,0x80,0xe0,0x48,0x5,0x5,0x80,0x20,0x8,0x0,0x1,0x2,0x0,0x0,0xa5,0x4,0x0,0x0};
 for(unsigned fault=0;fault<15;++fault){
  N n;E l;T r;setup(n,l,r);auto &e=l.events[0];
  e.phase=E::Running;e.ends=e.endWhilePending=e.flushAttempted=e.flushReason=0;
  e.startNs=489884304746ULL;e.endNs=0;e.uid=r.residencyUid=10783;
  r.status=0x201;r.frameBytes=1285;r.owner.index=164;r.residencyRevoked=0;
  r.submittedNs=489891810566ULL;r.completedNs=489900943733ULL;r.flushSubmittedNs=0;
  memcpy(r.response,reply,sizeof(reply));assert(n.lateTxSuccess(l,r));
  e.phase=E::Ended;e.ends=1;e.endNs=489904208074ULL;assert(n.lateTxSuccess(l,r));
  switch(fault){
   case 0:r.owner.pending=true;break;case 1:r.dma++;break;case 2:e.uid++;break;
   case 3:r.status=0x8e;break;case 4:r.residencyRevoked=1;break;case 5:r.reclaimed=0;break;
   case 6:e.notificationDropped=1;break;case 7:e.endNs=r.completedNs;break;
   case 8:r.submittedNs=e.startNs+16384000;break;case 9:e.flushAttempted=1;break;
   case 10:r.response[6]++;break;case 11:l.physicalStops=1;break;case 12:e.endWhilePending=1;break;
   case 13:r.error=124;break;case 14:r.completedNs=e.startNs+16383999;break;
  }
  assert(!n.lateTxSuccess(l,r));
 }
 // C125zw UID 15224: captured notifications and host timestamps, using
 // the reference flush receipt because the old collector omitted its bytes.
 {
  N n;E l;T r;setup(n,l,r);auto &v=l.events[0];
  const uint8_t start[]={26,23,94,21,127,60,0,0,120,59,0,0,1,0,0,0,1,0,0,0,1,0,0,0};
  const uint8_t end[]={86,69,94,21,128,60,0,0,120,59,0,0,1,0,0,0,2,0,0,0,0,0,0,0};
  v.phase=E::AwaitStart;v.starts=v.ends=0;v.uid=r.residencyUid=15224;
  v.requestClockKnown=true;v.requestGp2=358482368;v.requestedNs=376124370839ULL;
  assert(l.notify(start,sizeof(start),5,6,376129935788ULL));
  assert(l.notify(end,sizeof(end),5,6,376141786191ULL));
  r.submittedNs=376140794951ULL;r.completedNs=376141959186ULL;
  r.flushSubmittedNs=v.endNs+1;
  assert(n.reclaimedTxEnd(l,r));
  v.notifications[1][8]^=1;assert(!n.reclaimedTxEnd(l,r));v.notifications[1][8]^=1;
  v.notifications[1][20]=1;assert(!n.reclaimedTxEnd(l,r));v.notifications[1][20]=0;
  v.flushReceipt.replies=0;assert(!n.reclaimedTxEnd(l,r));
 }
 for(unsigned fault=0;fault<32;++fault){N n;E e;T r;setup(n,e,r);assert(n.reclaimedTxEnd(e,r));auto &v=e.events[0];
  switch(fault){
   case 0:r.owner.pending=true;break;case 1:r.owner.phase=ItlAwdl::AuxTxPhase::Stopped;break;
   case 2:r.owner.generation++;break;case 3:r.dma++;break;case 4:r.serial++;break;
   case 5:r.reclaimed=0;break;case 6:r.stopReclaimed=1;break;case 7:r.replies++;break;
   case 8:r.status=0x201;break;case 9:r.error=124;break;case 10:r.frameControl=0xd0;break;
   case 11:r.residencyUid++;break;case 12:r.residencyEventScope=1;break;case 13:r.residencyRevoked=0;break;
   case 14:v.phase=E::Uncertain;break;case 15:v.ends=0;break;case 16:v.failures=1;break;
   case 17:v.notificationDropped=1;break;case 18:v.endWhilePending=0;break;case 19:v.flushReason=3;break;
   case 20:v.flushReceipt.error=5;break;case 21:v.flushReceipt.replies=0;break;case 22:v.flushReceipt.packet[4]++;break;
   case 23:v.flushReceipt.packet[6]++;break;case 24:e.physicalStops=1;break;case 25:e.thread=1;break;
   case 26:r.submittedNs=v.endNs;break;case 27:r.flushSubmittedNs=v.endNs-1;break;
   case 28:r.completedNs=r.flushSubmittedNs-1;break;case 29:r.response[6]++;break;
   case 30:r.responseBytes--;break;case 31:r.residencyCompletion=1;break;
  }
  assert(!n.reclaimedTxEnd(e,r));
 }
 puts("PASS actual C46 drained data receipt; 32 fault cases reject missing/stale END, ACK, UID, DMA, reply, queue identity and time ordering; no reclaim or RF authority");
}
