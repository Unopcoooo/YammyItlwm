// SPDX-License-Identifier: GPL-2.0-or-later
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cassert>
#include <cstdio>
#include <thread>
#include <atomic>
#include "coexistence-native-abi.hpp"
#include "ListenerContextTrace.hpp"
#include "ListenerStationLease.hpp"
using namespace ItlP2p;
static SharedMacResources::Ticket ticket(uint64_t serial=1){SharedMacResources::Ticket t;
 t.serial=serial;t.generation=7;t.dmaEpoch=11;t.mac=1;t.role=2;t.separate=true;return t;}
int main(){
 (void)&iwm_rx_packet_payload_len;
 static_assert(sizeof(iwm_add_sta_cmd_v7)==44 && sizeof(iwm_add_sta_cmd)==48,"actual station ABI");
 static_assert(offsetof(iwm_add_sta_cmd,sta_id)==16 && offsetof(iwm_add_sta_cmd,tfd_queue_msk)==40,"station offsets");
 auto t=ticket();ListenerStationLease l;
 {auto p=t;p.role=6;iwm_add_sta_cmd c={};assert(listenerStation(c,p,true,true)==48);
  for(auto b:c.addr)assert(b==255);assert(le32toh(c.tfd_queue_msk)==4);
  auto q=listenerQueueCommand(true,6);assert(q.tx_fifo==3 && q.scd_queue==2 && q.tid==8);
  p.role=5;assert(!listenerStation(c,p,true,true));}

 assert(!l.acquire(t,true));assert(l.initialize(7,11));assert(!l.acquire(t,false));
 {ListenerStationLease::QueueWriter writer(l,true);assert(writer);assert(!l.initialize(8,12));assert(!l.acquire(t,true));}
 assert(!l.pristine(7,11));assert(l.initialize(7,11));assert(l.acquire(t,true));
 {ListenerStationLease::QueueWriter writer(l,true);assert(!writer);}
 {ListenerStationLease::QueueWriter ordinary(l,false);assert(ordinary);}
 assert(!l.release(ticket(2),true));l.completed(t,true,true);assert(l.confirmedPresent(t));assert(!l.release(t,true));
 l.completed(t,false,true);assert(!l.release(t,false));assert(l.release(t,true));
 for(unsigned n=0;n<32;++n){assert(l.acquire(t,true));l.completed(t,true,true);l.completed(t,false,true);assert(l.release(t,true));}
 assert(l.acquire(t,true));l.completed(t,true,false);assert(!l.release(t,true));assert(!l.hardwareStopped(11));
 assert(l.hardwareStopped(12));assert(!l.release(t,true));assert(l.initialize(8,12));auto fresh=ticket(2);fresh.generation=8;fresh.dmaEpoch=12;
 assert(l.acquire(fresh,true));assert(!l.release(t,true));l.completed(fresh,false,true);assert(l.release(fresh,true));
 l.foreignStationMutation();assert(!l.pristine(8,12));assert(l.initialize(7,11));l.foreignQueueMutation();assert(!l.acquire(t,true));
 // An actual native queue writer stays excluded for its entire operation, across image changes.
 assert(l.initialize(7,11));std::atomic<bool> entered(false),finish(false);
 std::thread worker([&]{ListenerStationLease::QueueWriter w(l,true);assert(w);entered=true;while(!finish.load())std::this_thread::yield();});
 while(!entered.load())std::this_thread::yield();assert(!l.initialize(8,12));assert(!l.acquire(t,true));finish=true;worker.join();
 assert(!l.acquire(t,true));assert(l.initialize(7,11));
 for(unsigned api=0;api<2;++api){iwm_add_sta_cmd c={};auto n=listenerStation(c,t,api);assert(n==(api?48u:44u));
  assert(c.sta_id==2 && le32toh(c.mac_id_n_color)==1 && le16toh(c.tid_disable_tx)==0xffff);
  assert(!c.tfd_queue_msk && !c.add_modify && !c.station_flags && c.station_type==api);
  for(auto b:c.addr)assert(b==0);}
 ListenerCommandRecord r;r.command=IWM_ADD_STA;r.queue=0;r.slot=3;r.responseCount=1;
 r.generationBefore=r.generationAfter=7;r.dmaBefore=r.dmaAfter=11;r.responseLength=r.responseCopied=12;
 auto p=reinterpret_cast<iwm_rx_packet*>(r.response);p->len_n_flags=htole32(8);p->hdr.code=IWM_ADD_STA;p->hdr.qid=0;p->hdr.idx=3;p->data[0]=1;
 assert(listenerStationReply(r,t,true));
 for(unsigned bad=0;bad<11;++bad){auto b=r;auto q=reinterpret_cast<iwm_rx_packet*>(b.response);
  switch(bad){case 0:b.responseCount=2;break;case 1:b.generationAfter++;break;case 2:b.dmaAfter++;break;
   case 3:q->hdr.idx++;break;case 4:q->hdr.qid++;break;case 5:q->hdr.flags=IWM_CMD_FAILED_MSK;break;
   case 6:q->data[0]=2;break;case 7:b.nativeError=5;break;case 8:b.responseCopied=8;break;
   case 9:q->hdr.code=IWM_REMOVE_STA;break;case 10:b.responseCount=0;break;}
  assert(!listenerStationReply(b,t,true));}
 r.command=IWM_REMOVE_STA;p->hdr.code=IWM_REMOVE_STA;p->len_n_flags=htole32(4);r.responseLength=r.responseCopied=8;
 assert(listenerStationReply(r,t,false));
 r.responseLength=r.responseCopied=12;p->len_n_flags=htole32(8);memset(p->data,0,4);
 assert(listenerStationReply(r,t,false));p->data[0]=1;assert(!listenerStationReply(r,t,false));
 p->data[0]=0;r.responseCount=2;assert(!listenerStationReply(r,t,false));
 // C10: an enabled or uncertain queue prevents station ownership release.
 ListenerStationLease queues;assert(queues.initialize(7,11));assert(queues.acquire(t,true));assert(queues.setupQueueReady(t));
 assert(queues.beginQueue(t));assert(queues.queueEvidence()==1 && !queues.queueClear());
 {ListenerStationLease::QueueWriter unauthorized(queues,true);assert(!unauthorized);}
 {ListenerStationLease::QueueWriter owner(queues,true,true);assert(owner);}
 queues.finishQueue(t,true,true);queues.completed(t,true,true);assert(queues.queueEvidence()==2 && !queues.release(t,true));
 assert(queues.beginQueue(t));queues.finishQueue(t,false,false);assert(!queues.queueClear());
 queues.finishQueue(t,false,true);assert(queues.queueClear());queues.completed(t,false,true);assert(queues.release(t,true));
 auto q=listenerQueueCommand(true);assert(q.sta_id==2 && q.scd_queue==2 && q.tid==8 && q.window==64 && q.tx_fifo==1 && q.enable==1);
 r={};r.command=IWM_SCD_QUEUE_CFG;r.length=sizeof(iwm_scd_txq_cfg_cmd);r.slot=4;r.queue=0;r.responseCount=1;r.responseCopied=r.responseLength=12;
 r.generationBefore=r.generationAfter=7;r.dmaBefore=r.dmaAfter=11;memcpy(r.payload,&q,sizeof(q));
 p=reinterpret_cast<iwm_rx_packet*>(r.response);p->len_n_flags=htole32(8);p->hdr.code=IWM_SCD_QUEUE_CFG;p->hdr.idx=4;
 p->data[0]=0;p->data[1]=2;p->data[2]=8;p->data[3]=2;assert(listenerQueueReply(r,t));
 p->data[3]=3;assert(!listenerQueueReply(r,t));p->data[3]=2;r.responseCount=2;assert(!listenerQueueReply(r,t));
 r.responseCount=1;memset(p->data,0,4);assert(!listenerQueueReply(r,t));
 r.responseCopied=r.responseLength=8;p->len_n_flags=htole32(4);assert(listenerQueueReply(r,t));
 puts("PASS station lease: native v7/v10 ABI, disabled TIDs/zero queue mask, writer-vs-lease exclusion across waits/reset, unknown completion, epochs/ABA and exact native reply");
}
