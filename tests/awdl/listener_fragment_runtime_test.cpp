#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include "coexistence-native-abi.hpp"
#include "ListenerContextTrace.hpp"
using E=ItlP2p::ListenerTimeEvent;using T=ItlP2p::SharedMacResources::Ticket;
static uint64_t nowNs=1000000000;static uint64_t itlAwdlRocNowNs(){return nowNs;}
struct ItlIwm {
 struct {unsigned txCount=0;}awdlNativeDiscovery;
 ItlIwm *getController(){return this;}
 uint64_t reportedUmiEpoch=0;
 bool reportedUmiAck=false;
 bool dmaDetaching=false;struct {uint32_t sc_generation=5;}com;uint64_t dmaEpoch=6;
 struct Loop{bool inGate(){return true;}}loop;Loop *getMainWorkLoop(){return &loop;}
 struct Gate{void *last=nullptr,*watched=nullptr;unsigned wakes=0,watchedWakes=0;void commandWakeup(void*p,bool){last=p;++wakes;if(p==watched)++watchedWakes;}}gate;Gate *getMainCommandGate(){return &gate;}
 struct Station{bool owns(const T&){return true;}}awdlListenerStation;
 ItlP2p::ListenerContextTrace awdlListenerContextTrace;
 bool awdlPeerBlockAck(const iwm_rx_packet*);
 void awdlSharedTimeEventNotify(const void*,size_t);bool awdlSharedManagementResponse(const iwm_rx_packet*);
};
struct ItlNativeTxPair;
struct Tx {ItlIwm *hal;T ticket;ItlP2p::SharedManagementTx evidence;unsigned queueId=2,stationId=2,calls=0,reclaims=0;bool stopped=false;void *held=this;struct Buffer{void *m;} buffer{this};
 ItlNativeTxPair *pair=nullptr;uint64_t umiEpoch=0;uint32_t umiToken=0;
 bool matching(unsigned i,void *next=nullptr){return held && i==evidence.owner.index && (!next || (pair && next!=held));}
 bool matchingBatch(unsigned i,void *const *members,unsigned count){return count && members[0]==held && i==evidence.owner.index;}
 bool reclaimBatch(unsigned i,unsigned q,Buffer &,void *const *members,unsigned count){assert(q==stationId && matchingBatch(i,members,count));++reclaims;held=buffer.m=nullptr;return true;}
 bool reclaim(unsigned i,unsigned q,Buffer &,void *next=nullptr){assert(q==stationId && matching(i,next));++reclaims;held=buffer.m=nullptr;return true;}
 void publish(){hal->awdlListenerContextTrace.management=evidence;}
 explicit Tx(ItlIwm *h):hal(h){}
 Tx(ItlIwm *h,T t,ItlP2p::SharedManagementTx e):hal(h),ticket(t),evidence(e){}
};
using ItlSharedManagementTx=Tx;
struct ItlNativeTxPair {Tx second,third,fourth;struct {uint8_t bytes[64]={};}firstPacket,packets[3];
#include "native-pair-receipt.inc"
};
static Tx *itlSharedManagementTx=nullptr;
static void itlSharedUmiFinish(ItlIwm *controller,ItlIwm *h,uint64_t epoch,uint32_t token,bool submitted,bool ack,uint32_t status){
 assert(h==controller && !itlSharedManagementTx && token==17 && submitted);
 assert(ack==(status==IWM_TX_STATUS_SUCCESS));h->reportedUmiEpoch=epoch;h->reportedUmiAck=ack;
}
#include "listener-fragment-notify-method.inc"
#include "listener-fragment-response-method.inc"
static T ticket(){T t;t.serial=3;t.generation=5;t.dmaEpoch=6;t.mac=1;t.phy=1;t.homePhy=0;t.role=6;t.separate=true;return t;}
static void setup(ItlIwm &h,bool management=false,unsigned uid=42){auto &l=h.awdlListenerContextTrace.residency;auto t=ticket();assert(l.reset(t)&&l.beginAdd(t,123,nowNs,!management));
 auto &e=l.events[0];uint8_t raw[24]={};E::word(raw,20);raw[4]=0x29;raw[6]=1;E::word(raw+12,management?9:4);E::word(raw+16,uid);E::word(raw+20,1);
 l.beginCommand(0x29,0,1);l.reply(0x29,0,1,5,6,raw,24);assert(l.finish(0,reinterpret_cast<iwm_rx_packet*>(raw),24,5,6));assert(e.phase==E::AwaitStart);}
static void note(ItlIwm &h,unsigned action,unsigned gp2=100000,unsigned status=1,unsigned uid=42){uint8_t n[24]={};E::word(n,gp2);E::word(n+8,uid);E::word(n+12,1);E::word(n+16,action);E::word(n+20,status);nowNs+=1000;h.awdlSharedTimeEventNotify(n,24);}
static void witness(ItlIwm &h,unsigned gp2){assert(h.awdlListenerContextTrace.residency.noteReceive(ticket(),gp2,++nowNs));}
static void submit(ItlIwm &h,Tx&p){auto &l=h.awdlListenerContextTrace.residency;p.evidence.residencyUid=l.uid();p.evidence.residencyFragment=l.events[0].fragmentSerial;
 assert(p.evidence.begin(5,6,3,0,nowNs,243));l.events[0].admissionStage=5;l.events[0].admissionBeforeNs=nowNs;itlSharedManagementTx=&p;h.gate.watched=&p;}
static void complete(ItlIwm &h,unsigned status=0x201,unsigned rate=0){std::vector<uint8_t> raw(sizeof(iwm_rx_packet)+sizeof(iwm_tx_resp)+sizeof(iwm_agg_tx_status)+4);
 auto p=reinterpret_cast<iwm_rx_packet*>(raw.data());p->len_n_flags=htole32(uint32_t(raw.size()-4));p->hdr.code=IWM_TX_CMD;p->hdr.qid=2;
 auto tx=reinterpret_cast<iwm_tx_resp*>(p->data);tx->frame_count=1;tx->ra_tid=0x28;tx->byte_cnt=htole16(itlSharedManagementTx->evidence.frameBytes);tx->frame_ctrl=htole16(0xd0);tx->status[0].status=htole16(status);tx->initial_rate=htole32(rate);p->data[sizeof(iwm_tx_resp)+sizeof(iwm_agg_tx_status)]=1;
 assert(h.awdlSharedManagementResponse(p));}
static void pairReplay(bool reverse,bool splitEnd,unsigned queue){
 ItlIwm h;setup(h,true);auto &lease=h.awdlListenerContextTrace.residency;lease.nativeData=true;
 h.awdlNativeDiscovery.txCount=7;note(h,1);const auto start=nowNs;Tx first(&h);first.ticket=ticket();
 ItlNativeTxPair pair(&h);pair.count=2;first.pair=&pair;pair.second.ticket=first.ticket;itlSharedManagementTx=&first;
 first.queueId=pair.second.queueId=queue;first.stationId=pair.second.stationId=queue==18?5:2;
 for(unsigned j=0;j<2;++j){
  auto &r=j?pair.second.evidence:first.evidence;r.residencyUid=42;r.residencyEventScope=2;r.requestedRate=13;
  assert(r.begin(5,6,3,j?0:255,++nowNs,1200+j,8,queue));lease.frameSubmitted(42,nowNs,true);
 }
 auto reply=[&](unsigned j,bool stale){
  uint8_t raw[sizeof(iwm_rx_packet)+sizeof(iwm_tx_resp)+sizeof(iwm_agg_tx_status)+4]={};
  auto p=reinterpret_cast<iwm_rx_packet*>(raw);p->len_n_flags=htole32(sizeof(raw)-4);
  p->hdr.code=IWM_TX_CMD;p->hdr.qid=queue;p->hdr.idx=j?0:255;auto t=reinterpret_cast<iwm_tx_resp*>(p->data);
  t->ra_tid=uint8_t((first.stationId<<4)|(queue==18?8:0));t->frame_count=1;t->byte_cnt=htole16(1200+j);t->frame_ctrl=htole16(8);t->status[0].status=htole16(j?0x82:1);
  p->data[sizeof(iwm_tx_resp)+sizeof(iwm_agg_tx_status)]=stale?5:uint8_t(p->hdr.idx+1);
  if(queue==18){
   p->hdr.qid=2;assert(!h.awdlSharedManagementResponse(p));p->hdr.qid=queue;
   t->ra_tid=0x28;assert(!first.evidence.responseMatches(p,5,6,3) && !pair.second.evidence.responseMatches(p,5,6,3));t->ra_tid=0x58;
  }
  ++nowNs;assert(h.awdlSharedManagementResponse(p));
 };
 reply(reverse,true);assert(!pair.receipts[reverse].at);
 reply(reverse,false);const auto at=nowNs;reply(reverse,false);
 assert(pair.receipts[reverse].at==at && first.held && pair.second.held);
 h.awdlNativeDiscovery.txCount=3;if(splitEnd)note(h,2);
 reply(!reverse,false);
 assert(!first.held && !pair.second.held && first.reclaims==1 && pair.second.reclaims==1);
 assert(first.evidence.status==1 && pair.second.evidence.status==0x82);
 assert((reverse?pair.second:first).evidence.completedNs==at);
 assert((reverse?pair.second:first).evidence.residencyCompletion);
 assert((reverse?first:pair.second).evidence.residencyCompletion==!splitEnd);
 const auto finished=nowNs;
 if(!splitEnd)note(h,2);
 const auto usage=lease.windowUsage();assert(usage.backlogged==1 && usage.endDepthSum==3);
 assert(usage.windowNs==lease.events[0].endNs-start && usage.busyNs==(splitEnd?lease.events[0].endNs:finished)-start-1);
 assert(usage.endPending==splitEnd && !usage.emptyVisits);
 assert(usage.idleTailNs==(splitEnd?0:lease.events[0].endNs-finished));
 reply(0,false);assert(first.reclaims==1 && pair.second.reclaims==1);
 itlSharedManagementTx=nullptr;
}
template<unsigned count=2> static void transmitAggregate(unsigned protocol,bool partial,bool finalRetry=false){
 ItlIwm h;setup(h,true);note(h,1);Tx first(&h);first.ticket=ticket();ItlNativeTxPair pair(&h);
 for(unsigned i=4;i<count;i+=4)assert(pair.prepareRefill(&h,i));
 pair.count=count;first.pair=&pair;pair.second.ticket=first.ticket;itlSharedManagementTx=&first;
 auto &lane=h.awdlListenerContextTrace.peerLane;lane.serial=3;lane.phase=lane.Ready;lane.address[0]=2;
 lane.txBa.awaitingRenewedBatch=true;
 pair.firstPacket.bytes[20]=protocol;
 for(unsigned i=0;i<count;i++){
  auto &tx=pair.member(first,i);tx.ticket=first.ticket;tx.queueId=19;tx.stationId=5;
  assert(tx.evidence.begin(5,6,3,(255+i)%256,++nowNs,1200,8,19));
  tx.evidence.qosSequence=(4095+i)%4096;tx.evidence.requestedRate=0x104;
 }
 uint8_t raw[sizeof(iwm_rx_packet)+sizeof(iwm_tx_resp)+count*sizeof(iwm_agg_tx_status)+4]={};
 auto p=reinterpret_cast<iwm_rx_packet*>(raw);p->len_n_flags=htole32(sizeof(raw)-4);p->hdr.code=IWM_TX_CMD;p->hdr.qid=19;
 auto &tx=*reinterpret_cast<iwm_tx_resp*>(p->data);tx.frame_count=count;tx.ra_tid=0x50;tx.initial_rate=0x4104;
 for(unsigned j=0;j<count;++j){tx.status[j].qid=19;tx.status[j].idx=(255+count-1-j)%256;}
 if(count==4){
  tx.status[3].idx=tx.status[2].idx;
  assert(h.awdlSharedManagementResponse(p) && lane.txBaMultis==0);
  tx.status[3].idx=255;
 }
 assert(h.awdlSharedManagementResponse(p) && lane.txBaMultis==1 && !first.reclaims && !pair.second.reclaims);
 assert(lane.txAggregateMembers==count && !lane.txAggregateMediaUs && lane.txZeroMediaReports==1);
 assert(!lane.txZeroRateReports && !lane.txWideMembers);
 if(finalRetry){
  uint8_t single[sizeof(iwm_rx_packet)+sizeof(iwm_tx_resp)+sizeof(iwm_agg_tx_status)+4]={};
  auto sp=reinterpret_cast<iwm_rx_packet*>(single);sp->len_n_flags=htole32(sizeof(single)-4);sp->hdr.code=IWM_TX_CMD;sp->hdr.qid=19;sp->hdr.idx=0;
  auto &st=*reinterpret_cast<iwm_tx_resp*>(sp->data);st.ra_tid=0x50;st.frame_ctrl=0x88;st.byte_cnt=1202;st.frame_count=1;
  st.status[0].status=1;sp->data[sizeof(st)+sizeof(iwm_agg_tx_status)]=1;
  assert(h.awdlSharedManagementResponse(sp) && first.reclaims==1 && pair.second.reclaims==1);
  using Ack=ItlP2p::SharedManagementTx::AckResult;
  assert(first.evidence.ackResult(5,6,3)==Ack::Missing && pair.second.evidence.ackResult(5,6,3)==Ack::Acked);
  assert(!lane.txBaBatches && lane.txBaQosSingles==1 && lane.txBa.awaitingRenewedBatch && !lane.baEventCount);
  itlSharedManagementTx=nullptr;return;
 }
 uint8_t bytes[sizeof(iwm_rx_packet)+sizeof(iwm_ba_notif)]={};
 auto bp=reinterpret_cast<iwm_rx_packet*>(bytes);bp->len_n_flags=htole32(sizeof(bytes)-4);bp->hdr.code=IWM_BA_NOTIF;
 auto &ba=*reinterpret_cast<iwm_ba_notif*>(bp->data);ba.scd_flow=19;ba.sta_id=5;ba.seq_ctl=htole16(4095<<4);
 ba.scd_ssn=count-1;ba.bitmap=partial?1:(~uint64_t(0)>>(64-count));ba.txed=count;ba.txed_2_done=partial?1:count;
 assert(h.awdlPeerBlockAck(bp) && !first.reclaims && !lane.txBaBatches);
 ba.sta_addr[0]=2;assert(h.awdlPeerBlockAck(bp) && first.reclaims==1 && pair.second.reclaims==1);
 assert(lane.txBaBatches==1 && lane.txBaTcpConfirmed==(protocol==6) && lane.txBaQuicConfirmed==(protocol==17));
 for(unsigned i=0;i<count;++i){
  auto &member=pair.member(first,i);
  assert(member.reclaims==1 && member.evidence.baAcknowledged==(i==0 || !partial));
 }
 assert(lane.txBaFourConfirmed==(count==4));
 assert(lane.txBaDeepConfirmed==(count>4) && lane.txBaOverEightConfirmed==(count>8));
 assert(h.awdlPeerBlockAck(bp) && first.reclaims==1 && lane.txBaBatches==1);
 assert(lane.txAggregateMembers==count && lane.txZeroMediaReports==1);
 assert(!lane.txBa.awaitingRenewedBatch && lane.baEventCount==1 && lane.baEvents[0].kind==lane.TxRenewedBatch && lane.baEvents[0].detail==4095);
 itlSharedManagementTx=nullptr;
}
static void splitUpload(bool cumulative,bool late,bool earlierBit=false,bool cleanPrefix=false,bool staleWindow=false){
 ItlIwm h;setup(h,true);note(h,1);
 // A relinquished worker leaves its actual TX owner allocated until the matching late BA.
 auto first=new Tx(&h);first->ticket=ticket();first->calls=late?0:1;
 ItlNativeTxPair pair(&h);assert(pair.prepareRefill(&h,4));pair.count=8;
 first->pair=&pair;itlSharedManagementTx=first;
 auto &lane=h.awdlListenerContextTrace.peerLane;lane.serial=3;lane.phase=lane.Ready;lane.address[0]=2;
 pair.firstPacket.bytes[20]=17;
 for(unsigned i=0;i<pair.count;++i){
  auto &tx=pair.member(*first,i);tx.ticket=first->ticket;tx.queueId=19;tx.stationId=5;
  tx.evidence.residencyUid=staleWindow?41:42;tx.evidence.residencyEventScope=2;
  tx.evidence.qosSequence=(4093+i)&4095;tx.evidence.requestedRate=0x104;
  assert(tx.evidence.begin(5,6,3,(253+i)&255,++nowNs,1200,8,19));
 }
 if(late){first->evidence.owner.quarantine();first->evidence.error=124;}
 auto aggregate=[&](unsigned offset,unsigned rate,uint16_t mediaUs){
  uint8_t bytes[sizeof(iwm_rx_packet)+sizeof(iwm_tx_resp)+4*sizeof(iwm_agg_tx_status)+4]={};
  auto p=reinterpret_cast<iwm_rx_packet*>(bytes);p->len_n_flags=htole32(sizeof(bytes)-4);
  p->hdr.code=IWM_TX_CMD;p->hdr.qid=19;
  auto &tx=*reinterpret_cast<iwm_tx_resp*>(p->data);tx.frame_count=4;tx.ra_tid=0x50;tx.initial_rate=htole32(rate);
  tx.wireless_media_time=htole16(mediaUs);
  for(unsigned i=0;i<4;++i){tx.status[i].qid=19;tx.status[i].idx=(253+offset+i)&255;}
  assert(h.awdlSharedManagementResponse(p));
 };
 auto baReply=[&](unsigned retired,unsigned mask,unsigned acked,bool valid=true){
  uint8_t bytes[sizeof(iwm_rx_packet)+sizeof(iwm_ba_notif)]={};
  auto p=reinterpret_cast<iwm_rx_packet*>(bytes);p->len_n_flags=htole32(sizeof(bytes)-4);p->hdr.code=IWM_BA_NOTIF;
  auto &ba=*reinterpret_cast<iwm_ba_notif*>(p->data);ba.sta_id=5;ba.sta_addr[0]=valid?2:4;ba.scd_flow=19;
  ba.seq_ctl=htole16(4093<<4);ba.scd_ssn=htole16((4093+retired)&4095);ba.bitmap=mask;ba.txed=4;ba.txed_2_done=acked;
  assert(h.awdlPeerBlockAck(p));
 };
 // Retransmission reuses all four descriptors. Count both attempts, then match the latest rate to BA.
 aggregate(0,0,0);
 aggregate(0,0x4104,321);
 aggregate(4,0x400d014,456);
 baReply(8,0xff,4,false);baReply(9,0xff,4);assert(!pair.receipts[0].at && !lane.txBaBatches);
 if(cumulative){
  baReply(8,0xff,4);
  assert(!lane.txBaBatches && lane.txBaFrames==8);
 }else{
  baReply(4,cleanPrefix?0x0f:earlierBit?0x8b:0x0b,cleanPrefix?4:3);
  assert(pair.refillReady==(cleanPrefix && !late && !staleWindow));
  if(cleanPrefix && !late && !staleWindow)assert(pair.retiredPrefix==4 && first->held && h.gate.last==first);
  assert(lane.txBaBatches==1 && lane.txBaLastRate==0x4104 && !first->reclaims);
  const auto stamped=pair.receipts[0].at;
  baReply(4,0x0b,3);aggregate(0,0x4107,789);
  assert(pair.receipts[0].at==stamped && lane.txBaBatches==1);
  if(earlierBit){
   // A cached bit for slot 7 can account that MPDU, not prove a fresh aggregate on this BA.
   baReply(8,0x0b,3);assert(lane.txBaBatches==1 && lane.txBaAcked==4);
  }else{
   baReply(8,0xfb,4);
   assert(lane.txBaBatches==2 && lane.txBaLastRate==0x400d014 && lane.txBaAcked==(cleanPrefix?8u:7u));
  }
 }
 assert(lane.txBaMultis==3 && lane.txAggregateMembers==12 && lane.txAggregateMediaUs==777);
 assert(lane.txZeroMediaReports==1 && lane.txZeroRateReports==1);
 assert(lane.txWideMembers==4 && lane.txWideMediaUs==456 && lane.txWideMcsReports[4]==1);
 if(late){assert(!itlSharedManagementTx);return;}
 for(unsigned i=0;i<8;++i)assert(pair.member(*first,i).reclaims==1);
 baReply(8,0xff,4);assert(lane.txBaFrames==8);
 itlSharedManagementTx=nullptr;delete first;
}
static void singleUploadCompletion(bool blockAck,bool relinquished){
 ItlIwm h;setup(h,true);note(h,1);
 auto p=new Tx(&h);p->ticket=ticket();p->stationId=5;p->queueId=19;p->calls=relinquished?0:1;
 itlSharedManagementTx=p;h.gate.watched=p;
 auto &lane=h.awdlListenerContextTrace.peerLane;lane.serial=3;lane.phase=lane.Ready;lane.address[0]=2;
 p->evidence.qosSequence=4095;
 assert(p->evidence.begin(5,6,3,255,++nowNs,1200,8,19));
 p->evidence.owner.quarantine();p->evidence.error=124;
 if(blockAck){
  uint8_t bytes[sizeof(iwm_rx_packet)+sizeof(iwm_ba_notif)]={};
  auto msg=reinterpret_cast<iwm_rx_packet*>(bytes);msg->len_n_flags=htole32(sizeof(bytes)-4);msg->hdr.code=IWM_BA_NOTIF;
  auto &ba=*reinterpret_cast<iwm_ba_notif*>(msg->data);ba.sta_id=5;ba.scd_flow=19;
  ba.seq_ctl=htole16(4095<<4);ba.bitmap=1;ba.txed=ba.txed_2_done=1;
  assert(h.awdlPeerBlockAck(msg) && itlSharedManagementTx==p && p->held);
  ba.sta_addr[0]=2;assert(h.awdlPeerBlockAck(msg));
  assert(h.awdlPeerBlockAck(msg) && lane.txBaFrames==1 && lane.txBaAcked==1);
 }else{
  uint8_t bytes[sizeof(iwm_rx_packet)+sizeof(iwm_tx_resp)+sizeof(iwm_agg_tx_status)+4]={};
  auto msg=reinterpret_cast<iwm_rx_packet*>(bytes);msg->len_n_flags=htole32(sizeof(bytes)-4);
  msg->hdr.code=IWM_TX_CMD;msg->hdr.qid=19;msg->hdr.idx=255;
  auto &tx=*reinterpret_cast<iwm_tx_resp*>(msg->data);tx.frame_count=1;tx.byte_cnt=htole16(1202);
  tx.frame_ctrl=htole16(0x88);tx.seq_ctl=htole16(4095<<4);tx.status[0].status=htole16(IWM_TX_STATUS_SUCCESS);
  assert(h.awdlSharedManagementResponse(msg) && itlSharedManagementTx==p && p->held);
  tx.ra_tid=0x50;assert(h.awdlSharedManagementResponse(msg));
  assert(h.awdlSharedManagementResponse(msg)==!relinquished && lane.txBaQosSingles==1);
 }
 const auto &ev=h.awdlListenerContextTrace.management;
 assert(!ev.owner.pending && ev.reclaimed==1 && ev.replies==1 && ev.status==IWM_TX_STATUS_SUCCESS && h.gate.watchedWakes==1);
 if(relinquished)assert(!itlSharedManagementTx);
 else{assert(itlSharedManagementTx==p && !p->held);itlSharedManagementTx=nullptr;delete p;}
}
int main(){
 // NSS2 VHT80 reports may carry SGI and LDPC. Reject other stream counts, widths and invalid MCS.
 assert(ItlAwdl::listenerVht80Two(0x0c00f019));
 for(uint32_t rate:{0x0400d004u,0x0400d024u,0x0400c814u,0x0400d01au,0x4104u})
  assert(!ItlAwdl::listenerVht80Two(rate));
 for(unsigned status:{unsigned(IWM_TX_STATUS_SUCCESS),unsigned(IWM_TX_STATUS_DIRECT_DONE)}){
  // A returned owner can receive its real response after the blocking worker times out.
  ItlIwm h;setup(h,true);note(h,1);
  auto p=new Tx{&h,ticket(),{}};submit(h,*p);p->umiEpoch=8;p->umiToken=17;p->evidence.requestedRate=13;
  p->evidence.owner.quarantine();complete(h,status,13);
  assert(!itlSharedManagementTx && h.reportedUmiEpoch==8 && h.reportedUmiAck==(status==IWM_TX_STATUS_SUCCESS));
 }

 transmitAggregate<64>(6,false);transmitAggregate<63>(17,true);transmitAggregate<32>(6,false);
 transmitAggregate<16>(6,false);transmitAggregate<16>(17,true);transmitAggregate<9>(17,false);
 transmitAggregate<8>(17,true);splitUpload(false,false);splitUpload(false,false,false,true);splitUpload(false,false,false,true,true);splitUpload(true,false);splitUpload(false,true);
 splitUpload(false,false,true);
 for(bool ba:{false,true})for(bool relinquished:{false,true})singleUploadCompletion(ba,relinquished);
 transmitAggregate<4>(17,true);transmitAggregate<4>(6,false);transmitAggregate<3>(6,true);
 transmitAggregate(17,true);transmitAggregate(6,false);transmitAggregate(17,false,true);
 for(bool reverse:{false,true})for(bool end:{false,true})for(unsigned queue:{2u,18u})pairReplay(reverse,end,queue);
 for(bool revoke:{false,true}){ItlIwm h;setup(h);auto &l=h.awdlListenerContextTrace.residency;
  assert(!l.mayTransmit(ticket(),100001,false));note(h,0x11);
  assert(!l.mayTransmit(ticket(),100001) && l.mayTransmit(ticket(),100001,false));
  Tx p{&h,ticket(),{}};p.evidence.residencyReceiveRequired=0;submit(h,p);
  assert(l.submissionCurrent(42,1,false) && !l.submissionCurrent(42,1));
  if(revoke)note(h,0x20,101000);
  complete(h);assert(p.reclaims==1 && !p.evidence.owner.pending);
  assert(p.evidence.residencyCompletion==!revoke && p.evidence.residencyRevoked==revoke);
  itlSharedManagementTx=nullptr;
 }

 {ItlIwm h;setup(h);auto &l=h.awdlListenerContextTrace.residency;auto &e=l.events[0];
  note(h,1);assert(!l.mayTransmit(ticket(),100001));note(h,0x10,100001);witness(h,100002);assert(l.mayTransmit(ticket(),100003));
  note(h,0x20,101000);assert(!l.mayTransmit(ticket(),101001)&&e.phase==E::Running&&l.blocked());
  note(h,0x10,102000);assert(e.fragmentSerial==2&&!l.mayTransmit(ticket(),102001));assert(!l.mayTransmit(ticket(),101999,false)&&l.mayTransmit(ticket(),102001,false));assert(!l.noteReceive(ticket(),101999,++nowNs));
  witness(h,102001);assert(l.mayTransmit(ticket(),102002));note(h,0x20,103000);note(h,2,104000);
  assert(e.notificationCount==6&&e.totalWitnesses==2&&!e.witnesses&&!e.notificationDropped&&!l.blocked());}
 for(bool laterFragment:{false,true}){ItlIwm h;setup(h);auto &l=h.awdlListenerContextTrace.residency;note(h,0x11);witness(h,100001);Tx p{&h,ticket(),{}};submit(h,p);
  h.gate.last=nullptr;note(h,0x20,101000);assert(p.evidence.residencyRevoked&&h.gate.watchedWakes==1);
  assert(l.beginFlush(ticket(),123,nowNs, p.evidence.residencyRevoked));assert(l.events[0].flushReason==3&&p.evidence.owner.pending);l.flushThread=0;
  if(laterFragment){note(h,0x10,102000);witness(h,102001);assert(l.mayTransmit(ticket(),102002));}
  complete(h);assert(!p.evidence.owner.pending&&p.evidence.reclaimed==1&&p.reclaims==1&&!p.evidence.residencyCompletion);
  note(h,2,103000);assert(!l.blocked());itlSharedManagementTx=nullptr;}
 {ItlIwm h;setup(h);note(h,0x11);witness(h,100001);Tx p{&h,ticket(),{}};submit(h,p);complete(h);
  assert(p.evidence.residencyCompletion&&!p.evidence.residencyRevoked);note(h,0x22,101000);
  assert(p.evidence.residencyCompletion&&!p.evidence.residencyRevoked);itlSharedManagementTx=nullptr;}
 {ItlIwm h;setup(h);auto &l=h.awdlListenerContextTrace.residency;note(h,0x11);witness(h,100001);
  const auto before=l.events[0].notificationCount;note(h,0x11);assert(l.events[0].notificationCount==before&&l.mayTransmit(ticket(),100002));
  for(unsigned i=0;i<E::NotificationCapacity;++i)note(h,1,100010+i);assert(l.events[0].notificationDropped&&!l.mayTransmit(ticket(),100100));
  note(h,2,101000);assert(l.events[0].phase==E::Ended&&!l.blocked());assert(E::read(l.events[0].notifications[E::NotificationCapacity-1]+16)==2);}
 {ItlIwm h;setup(h);auto &l=h.awdlListenerContextTrace.residency;note(h,0x11);
  for(unsigned i=1;i<E::NotificationCapacity;++i)note(h,1,100000+i);
  assert(l.beginRemove(ticket(),123));note(h,0x10,101000);assert(l.events[0].notificationDropped);
  note(h,2,102000);assert(l.events[0].phase==E::Ended && l.blocked()); // REMOVE still awaits its own reply.
  uint8_t raw[24]={};E::word(raw,20);raw[4]=0x29;raw[6]=2;E::word(raw+12,0xffffffff);E::word(raw+16,42);E::word(raw+20,1);
  l.beginCommand(0x29,0,2);l.reply(0x29,0,2,5,6,raw,24);assert(l.finish(0,reinterpret_cast<iwm_rx_packet*>(raw),24,5,6));assert(!l.blocked());}
 {ItlIwm h;setup(h);auto &l=h.awdlListenerContextTrace.residency;note(h,0x11);note(h,0x20,101000);note(h,0x10,102000);note(h,0x20,103000);note(h,0x22,104000,0);
  assert(l.events[0].failures==1&&!l.events[0].fragmentFaults&&!l.blocked());}
 {ItlIwm h;setup(h);note(h,0x11,0xfffffff0);witness(h,0xfffffff1);assert(h.awdlListenerContextTrace.residency.mayTransmit(ticket(),0x10));note(h,0x22,0x20);assert(!h.awdlListenerContextTrace.residency.blocked());}
 for(unsigned failure=0;failure<7;++failure){ItlIwm h;setup(h);h.awdlListenerContextTrace.action=11;
  auto &l=h.awdlListenerContextTrace.residency;note(h,0x11);Tx p{&h,ticket(),{}};submit(h,p);
  p.evidence.frameBytes=40;p.evidence.residencyReceiveRequired=0;p.evidence.residencyEventScope=1;
  note(h,0x20,101000);assert(!p.evidence.residencyRevoked && !l.events[0].fragmentOpen);
  assert(l.eventSubmissionCurrent(42) && !l.eventSubmissionCurrent(43));
  if(failure==0)note(h,0x10,102000);
  if(failure==1)note(h,2,102000);
  if(failure==2)note(h,0x10,102000,0);
  if(failure==3)l.events[0].notificationDropped=1;
  if(failure==4)l.events[0].fragmentFaults=1;
  if(failure==5)l.events[0].unexpectedFragments=1;
  if(failure==6)nowNs=l.events[0].startNs+E::ReceiveDurationTu*1024000ULL;
  // No RX is needed for untimed warmup; original-fragment formal completion stays false.
  assert(!l.submissionCurrent(42,1,false));
  complete(h);assert(p.evidence.reclaimed==1 && !p.evidence.owner.pending);
  assert(p.evidence.residencyCompletion==(failure==0));
  itlSharedManagementTx=nullptr;
 }
 {ItlIwm h;setup(h);h.awdlListenerContextTrace.action=11;
  note(h,0x11);Tx p{&h,ticket(),{}};submit(h,p);p.evidence.residencyEventScope=1;p.evidence.residencyReceiveRequired=0;
  note(h,0x20,101000);complete(h);assert(p.evidence.residencyCompletion && !p.evidence.residencyRevoked);
  itlSharedManagementTx=nullptr;
 }
 for(unsigned failure=0;failure<6;++failure){ItlIwm h;setup(h,true,0);h.awdlListenerContextTrace.action=11;
  auto &l=h.awdlListenerContextTrace.residency;note(h,1,100000,1,0);Tx p{&h,ticket(),{}};submit(h,p);
  p.evidence.residencyEventScope=2;p.evidence.residencyReceiveRequired=0;
  assert(!p.evidence.residencyFragment && l.eventSubmissionCurrent(0,2) && !l.eventSubmissionCurrent(1,2));
  assert(!l.eventSubmissionCurrent(0,1) && !l.eventSubmissionCurrent(0,3));
  nowNs+=6000000;
  if(failure==1)note(h,2,106000,1,0);
  if(failure==2)note(h,1,106000,0,0);
  if(failure==3)note(h,0x10,106000,1,0);
  if(failure==4)nowNs=l.events[0].startNs+E::DurationTu*1024000ULL;
  if(failure==5)l.events[0].notificationDropped=1;
  complete(h);assert(p.reclaims==1 && !p.evidence.owner.pending);
  assert(p.evidence.residencyCompletion==(failure==0));
  if(failure==1 || failure==2 || failure==3)assert(p.evidence.residencyRevoked);
  itlSharedManagementTx=nullptr;
 }
 puts("PASS production fragment/response hooks: six boundaries, combined events, fresh RX per fragment, wrap, stale RX, pending wake/DROP, late completion retires only, success before END, duplicates and overflow END");
}
