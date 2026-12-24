#include <cassert>
#include <cstring>
#include <cstdio>
#include <vector>
#include <libkern/OSByteOrder.h>
#define htole16(x) OSSwapHostToLittleInt16(x)
#include "contracts.hpp"
#include "ListenerDescriptor.hpp"
#include "NativeUmi.hpp"
#include "NativePeerRegistration.hpp"
using mbuf_t=struct FakeMbuf*;
struct FakeMbuf {uint8_t data[2304]={};size_t length=0,packet=0,offset=0;};
static unsigned allocations=0,frees=0;
static uint64_t *changeEpoch=nullptr;
constexpr int MBUF_DONTWAIT=0;
static int mbuf_allocpacket(int,size_t,unsigned*,mbuf_t *out){*out=new FakeMbuf;++allocations;if(changeEpoch)++*changeEpoch;return 0;}
static mbuf_t mbuf_next(mbuf_t){return nullptr;}
static size_t mbuf_maxlen(mbuf_t){return 2304;}
static void mbuf_setlen(mbuf_t m,size_t n){m->length=n;}
static void mbuf_pkthdr_setlen(mbuf_t m,size_t n){m->packet=n;}
static void *mbuf_data(mbuf_t m){return m->data+m->offset;}
static void mbuf_adj(mbuf_t m,size_t n){m->offset+=n;m->length-=n;m->packet-=n;}
static size_t mbuf_len(mbuf_t m){return m->length;}
static size_t mbuf_pkthdr_len(mbuf_t m){return m->packet;}
static void mbuf_freem(mbuf_t m){++frees;delete m;}
struct Map {struct {void *vaddr;size_t size;}dma;};
struct IOPhysicalSegment {uint64_t location,length;};
static unsigned bus_dmamap_packet(Map *map,mbuf_t m,IOPhysicalSegment *segments,unsigned,bool){
 memcpy(map->dma.vaddr,mbuf_data(m),m->length);segments[0]={0xa12345000ull,m->length};return 1;
}
constexpr unsigned IWM_TX_RING_COUNT=256,IWM_TFD_QUEUE_SIZE_BC_DUP=64,IWM_TFD_QUEUE_SIZE_MAX=256;
struct iwm_agn_scd_bc_tbl {uint16_t tfd_offset[320];};
#define IWM_HBUS_TARG_WRPTR 0
static unsigned doorbells=0;
#define IWM_WRITE(sc,reg,value) do { assert(((value)>>8)==2);++doorbells;(void)(sc); } while(0)
struct Data {mbuf_t m=nullptr;void *in=nullptr;bool commandPending=false;Map *map=nullptr;uint64_t cmd_paddr=0,scratch_paddr=0;int totlen=0;uint16_t fc=0;int txrate=0,txmcs=0;uint8_t info[8]={};};
struct Ring {iwm_tfd *desc=nullptr;iwm_device_cmd *cmd=nullptr;int queued=0,cur=0,tail=0;Data data[256];};
struct ItlIwm {struct {uint32_t sc_generation=5;Ring txq[20];struct {void *vaddr=nullptr;}sched_dma;}com;
 uint64_t dmaEpoch=6;bool dmaDetaching=false;unsigned reset=0;
 void iwm_reset_sched(decltype(com)*,int q,int slot,uint8_t sta){assert((q==2 || q==19) && slot>=0 && sta==2);++reset;}
 void iwm_txd_done(decltype(com)*,Data *d){auto m=d->m;d->m=nullptr;d->totlen=0;mbuf_freem(m);}
};
#include "ListenerDmaRuntime.hpp"
int main(){
 ItlIwm hal;ItlListenerDma port(&hal);iwm_device_cmd commands[256];iwm_tfd desc[256];iwm_agn_scd_bc_tbl table[20]={};uint8_t bounce[2304];
 auto &q=hal.com.txq[2];q.cmd=commands;q.desc=desc;hal.com.sched_dma.vaddr=table;Map map={{bounce,sizeof(bounce)}};
 for(auto &d:q.data){d.map=&map;d.cmd_paddr=0xc12345000ull;d.scratch_paddr=d.cmd_paddr+sizeof(iwm_cmd_header)+offsetof(iwm_tx_cmd,scratch);}
 const uint8_t source[]={2,1,2,3,4,5};uint8_t frame[290]={};assert(ItlAwdl::buildAuxTxProbe(source,42,frame));
 for(unsigned i=0;i<513;++i){
  unsigned slot=i%256;assert(unsigned(q.cur)==slot && port.ringIdle(slot));ItlListenerDma::Buffer b;
  const unsigned lengths[]={40,243,290};assert(!port.prepare(frame,lengths[i%3],source,b));iwm_device_cmd cmd;iwm_tfd tfd;uint16_t scheduler;
  uint8_t fresh[290];memcpy(fresh,frame,sizeof(fresh));fresh[32]^=1;const auto allocated=allocations;
  assert(!port.replacePrepared(fresh,lengths[i%3]+1,b));
  fresh[10]^=2;assert(!port.replacePrepared(fresh,lengths[i%3],b));fresh[10]^=2;
  auto saved=bounce[0];bounce[0]^=1;assert(!port.replacePrepared(fresh,lengths[i%3],b));bounce[0]=saved;
  auto mapSize=map.dma.size;map.dma.size=1;assert(!port.replacePrepared(fresh,lengths[i%3],b));map.dma.size=mapSize;
  assert(port.replacePrepared(fresh,lengths[i%3],b));assert(allocations==allocated && !q.queued);
  assert(!memcmp(bounce,fresh+24,lengths[i%3]-24) && !memcmp(mbuf_data(b.m),fresh+24,lengths[i%3]-24));
  assert(!ItlIbss::monitorStationDescriptor(false,2,2,b.frame,b.length,b.commandAddress,b.scratchAddress,b.segments,b.count,slot,1,0,2000,cmd,tfd,scheduler,ItlIbss::ListenerOfdmRate::Mbps24));
  assert(!ItlIbss::monitorStationDescriptor(false,2,2,b.frame,b.length,b.commandAddress,b.scratchAddress,b.segments,b.count,slot,1,0,2000,cmd,tfd,scheduler,ItlIbss::ListenerOfdmRate::Mbps6,true));
  assert(ItlIbss::monitorStationDescriptor(false,2,2,b.frame,b.length,b.commandAddress,b.scratchAddress,b.segments,b.count,slot,1,0,2000,cmd,tfd,scheduler));
  port.stage(slot,b,cmd,tfd,scheduler);assert(!port.replacePrepared(fresh,lengths[i%3],b));port.doorbell();assert(port.matching(slot));
  assert(!port.reclaim((slot+1)%256,2,b));assert(port.held && q.queued==1);
  assert(port.reclaim(slot,2,b));assert(!port.held && !b.m && !q.data[slot].m && port.ringIdle(q.cur));
  assert(!port.reclaim(slot,2,b));
 }
 {
  uint8_t peer[]={2,3,4,5,6,7},payload[]={1,1,0,0};
  uint8_t mi[64];size_t length=0;
  assert(ItlAwdl::buildNativeUmiFrame(peer,source,payload,sizeof(payload),7,8,mi,sizeof(mi),length));
  ItlListenerDma::Buffer b;assert(!port.prepare(mi,length,source,b));
  iwm_device_cmd cmd;iwm_tfd tfd;uint16_t scheduler;
  auto descriptor=[&](unsigned sta,unsigned lane,bool ack){
   return ItlIbss::monitorStationDescriptor(false,sta,lane,mi,length,b.commandAddress,b.scratchAddress,b.segments,b.count,q.cur,1,0,2000,
                                             cmd,tfd,scheduler,ItlIbss::ListenerOfdmRate::Mbps6,ack);
  };
  assert(descriptor(2,2,true));
  const auto tx=reinterpret_cast<iwm_tx_cmd*>(cmd.data);
  assert(tx->sta_id==2 && tx->tid_tspec==8 && (OSSwapLittleToHostInt32(tx->tx_flags)&IWM_TX_CMD_FLG_ACK));
  assert(!descriptor(2,2,false) && !descriptor(5,18,true));
  mi[30]=0;assert(!descriptor(2,2,true));
  mi[30]=3;memset(mi+4,255,6);assert(!descriptor(2,2,true));
  port.discardBuffer(b);
 }
 {ItlAwdl::NativePeerKey peer;peer.generation=5;peer.epoch=1;peer.mac[0]=2;peer.mac[5]=6;
  assert(ItlAwdl::nativePeerIpv6FromMac(peer.mac,peer.ip));uint8_t data[80];size_t bytes=0;
  assert(ItlAwdl::nativePeerProbeFrame(peer,source,9,9,data,sizeof(data),bytes) && bytes==80);
  const unsigned slot=q.cur;ItlListenerDma::Buffer b;
  assert(!port.prepare(data,bytes,source,b));iwm_device_cmd cmd;iwm_tfd tfd;uint16_t scheduler;
  assert(ItlIbss::monitorStationDescriptor(false,2,2,b.frame,b.length,b.commandAddress,b.scratchAddress,b.segments,b.count,slot,1,3,2000,cmd,tfd,scheduler));
  const auto tx=reinterpret_cast<const iwm_tx_cmd*>(cmd.data);
  assert(tx->tid_tspec==0 && tx->sta_id==2 && !memcmp(tx+1,data,24));
  assert(OSSwapLittleToHostInt32(tx->rate_n_flags)==(13u|(1u<<14)));
  using ItlIbss::ListenerOfdmRate;
  assert(ItlIbss::listenerOfdmRate(true,6,data,bytes)==ListenerOfdmRate::Mbps6);
  assert(ItlIbss::listenerOfdmRate(false,149,data,bytes)==ListenerOfdmRate::Mbps6);
  assert(ItlIbss::listenerOfdmRate(true,149,data,bytes-1)==ListenerOfdmRate::Mbps6);
  const auto fast=ItlIbss::listenerOfdmRate(true,149,data,bytes);
  assert(fast==ListenerOfdmRate::Mbps24);
  assert(port.replacePrepared(data,bytes,b));
  assert(ItlIbss::monitorStationDescriptor(false,2,2,b.frame,b.length,b.commandAddress,b.scratchAddress,b.segments,b.count,slot,1,3,2000,cmd,tfd,scheduler,fast));
  assert(OSSwapLittleToHostInt32(tx->rate_n_flags)==(9u|(1u<<14)));
  assert(!(OSSwapLittleToHostInt32(tx->tx_flags)&IWM_TX_CMD_FLG_ACK));
  assert(ItlIbss::monitorStationDescriptor(false,2,2,b.frame,b.length,b.commandAddress,b.scratchAddress,b.segments,b.count,slot,1,3,2000,cmd,tfd,scheduler,ListenerOfdmRate::Mbps12,true));
  assert(OSSwapLittleToHostInt32(tx->rate_n_flags)==(5u|(1u<<14)) && (OSSwapLittleToHostInt32(tx->tx_flags)&IWM_TX_CMD_FLG_ACK));
  assert(OSSwapLittleToHostInt32(tx->life_time)==2000 && tx->data_retry_limit==1 && tx->rts_retry_limit==1);
  ItlIbss::listenerBulkRetry(cmd);
  assert(OSSwapLittleToHostInt32(tx->life_time)==4000 && tx->data_retry_limit==15 && tx->rts_retry_limit==3);
  ItlIbss::listenerBulkRetry(cmd,ItlIbss::kListenerTxLifetimeUs);
  assert(OSSwapLittleToHostInt32(tx->life_time)==2000 && tx->data_retry_limit==15);
  assert(!memcmp(bounce,data+24,56));
  uint8_t bulk[1100]={};memcpy(bulk,data,bytes);
  bulk[44]=3;bulk[45]=252; // IPv6 payload = 1100 - 80
  ItlIbss::Segment seg={b.segments[0].address,sizeof(bulk)-24};
  auto aggregate=[&](unsigned ssn){
   return ItlIbss::monitorStationDescriptor(false,5,19,bulk,sizeof(bulk),b.commandAddress,b.scratchAddress,&seg,1,
       slot,1,0,2000,cmd,tfd,scheduler,ListenerOfdmRate(0x104),true,int(ssn));
  };
  assert(!aggregate(slot+1) && aggregate(256+slot));
  auto qos=cmd.data+sizeof(iwm_tx_cmd);
  assert(qos[0]==0x88 && (ItlAwdl::dataLe16(qos+22)>>4)==256+slot && !ItlAwdl::dataLe16(qos+24));
  assert(tx->len==sizeof(bulk)+2 && !tx->tid_tspec && tx->sta_id==5 && tx->offload_assist==IWM_TX_CMD_OFFLD_PAD);
  assert((tx->tx_flags&IWM_TX_CMD_FLG_STA_RATE) && !(tx->tx_flags&IWM_TX_CMD_FLG_SEQ_CTL) && bulk[0]==8);
  assert(scheduler==ItlAwdl::auxUnencryptedSchedulerEntry(sizeof(bulk)+2,5));
  {
   uint8_t part[160];memcpy(part,bulk,sizeof(part));
   part[44]=0;part[45]=80;part[46]=6;part[82]=8770>>8;part[83]=8770&255;
   part[92]=0x80;part[93]=0x10;
   auto shortData=[&](unsigned queue,unsigned size){
    ItlIbss::Segment one={b.segments[0].address,uint16_t(size-24)};
    return ItlIbss::monitorStationDescriptor(false,5,queue,part,size,b.commandAddress,b.scratchAddress,&one,1,
       slot,1,0,2000,cmd,tfd,scheduler,ListenerOfdmRate(0x104),true,queue==19?int(slot):-1);
   };
   assert(shortData(19,160) && tx->len==162 && (tx->tx_flags&IWM_TX_CMD_FLG_STA_RATE));
   assert(!shortData(18,160));part[93]=0x11;assert(!shortData(19,160));part[93]=0x10;
   part[46]=17;assert(!shortData(19,160));part[46]=6;
   ++part[83];assert(!shortData(19,160));--part[83];
   part[45]=32;assert(!shortData(19,112));
  }
  auto encode=[&](unsigned code,bool ack){
   return ItlIbss::monitorStationDescriptor(false,2,2,bulk,sizeof(bulk),b.commandAddress,b.scratchAddress,&seg,1,slot,1,0,2000,cmd,tfd,scheduler,ListenerOfdmRate(code),ack);
  };
  for(unsigned i=0;i<8;++i){
   assert(encode(0x100+i,true));
   assert(OSSwapLittleToHostInt32(tx->rate_n_flags)==((1u<<14)|0x100|i));
  }
  assert(!encode(0x108,true) && !encode(0x100,false));
  assert(ItlIbss::monitorStationDescriptor(false,2,2,b.frame,b.length,b.commandAddress,b.scratchAddress,b.segments,b.count,slot,1,3,2000,cmd,tfd,scheduler));
  port.stage(slot,b,cmd,tfd,scheduler);port.doorbell();
  assert(port.reclaim(slot,2,b) && !port.held && port.ringIdle(q.cur));
 }
 {
  q.cur=q.tail=255;ItlListenerDma second(&hal);ItlListenerDma::Buffer firstBuffer,secondBuffer;
  uint8_t secondBounce[2304];Map secondMap={{secondBounce,sizeof(secondBounce)}};q.data[0].map=&secondMap;
  iwm_device_cmd cmd={};iwm_tfd tfd={};
  assert(!port.prepare(frame,40,source,firstBuffer));port.stage(255,firstBuffer,cmd,tfd,1);
  assert(!second.ringIdle(0) && !second.canStage(0,reinterpret_cast<mbuf_t>(&hal)));
  assert(!second.prepare(frame,40,source,secondBuffer,port.held));
  second.stage(0,secondBuffer,cmd,tfd,1);second.doorbell();
  assert(!port.ringIdle(1) && !port.canStage(1,second.held));
  assert(!second.reclaim(0,2,secondBuffer) && !port.reclaim(255,2,firstBuffer));
  assert(!port.reclaim(255,2,secondBuffer,second.held));
  assert(port.reclaim(255,2,firstBuffer,second.held) && q.queued==1 && q.tail==0 && q.data[0].m==second.held);
  assert(!port.reclaim(255,2,firstBuffer) && second.reclaim(0,2,secondBuffer));
  assert(second.ringIdle(1));q.data[0].map=&map;
 }
 {
  auto &ring=hal.com.txq[19];ring.cmd=commands;ring.desc=desc;ring.cur=ring.tail=254;
  constexpr unsigned count=ItlAwdl::PeerTxBa::MaxInFlight;
  std::vector<ItlListenerDma> members(count,ItlListenerDma(&hal));
  ItlListenerDma::Buffer buffers[count];mbuf_t owners[count]={};
  iwm_device_cmd cmd={};iwm_tfd tfd={};
  for(unsigned i=0;i<count;++i){
   auto &tx=members[i];tx.queueId=19;const unsigned slot=unsigned(ring.cur);
   ring.data[slot].map=&map;ring.data[slot].cmd_paddr=1;ring.data[slot].scratch_paddr=2;
   tx.olderCount=i?i-1:0;
   tx.older=owners;
   if(i>=2){
    auto saved=owners[0];owners[0]=nullptr;
    assert(!tx.canStage(slot,owners[i-1]));
    owners[0]=saved;
   }
   assert(!tx.prepare(frame,40,source,buffers[i],i?owners[i-1]:nullptr));
   owners[i]=tx.held;tx.stage(slot,buffers[i],cmd,tfd,1);
  }
  for(unsigned i=0;i<count;++i){
   const unsigned slot=(254+i)%256;
   assert(!members[i].matchingBatch(slot,owners+i,count-i-1));
   assert(members[i].reclaimBatch(slot,2,buffers[i],owners+i,count-i));
  }
  assert(!ring.queued && ring.tail==ring.cur);
 }
 {
  ItlAwdl::PeerRxBaWindow window;window.request.window=64;window.request.token=23;
  uint8_t answer[33],peer[6]={2,5,4,3,2,1};window.buildAnswer(answer,peer,source,0);
  iwm_device_cmd cmd={};iwm_tfd tfd={};uint16_t sched=0;
  ItlIbss::Segment segment={0xa12345000ull,9};const auto &d=q.data[q.cur];
  auto descriptor=[&](unsigned sta,unsigned ring,bool ack){return ItlIbss::monitorStationDescriptor(false,sta,ring,answer,sizeof(answer),d.cmd_paddr,d.scratch_paddr,&segment,1,q.cur,1,0,2000,cmd,tfd,sched,ItlIbss::ListenerOfdmRate::Mbps6,ack);};
  assert(!descriptor(2,2,true) && !descriptor(5,18,false) && descriptor(5,18,true));
  const auto &tx=*reinterpret_cast<iwm_tx_cmd*>(cmd.data);
  assert(tx.sta_id==5 && tx.tid_tspec==8 && (OSSwapLittleToHostInt32(tx.tx_flags)&IWM_TX_CMD_FLG_ACK));
  answer[24]=127;assert(!descriptor(5,18,true));
 }
 ItlListenerDma::Buffer b;changeEpoch=&hal.dmaEpoch;
 assert(port.prepare(frame,sizeof(frame),source,b)==113);assert(port.held && !q.queued);port.discardBuffer(b);changeEpoch=nullptr;
 assert(!port.held && allocations==frees && hal.reset==516+ItlAwdl::PeerTxBa::MaxInFlight && doorbells==515);
 puts("PASS actual shared DMA helper: stage and matching reclaim, wrong-slot/duplicate refusal, cursor wrap, allocation epoch change, exactly-once mbuf release");
}
