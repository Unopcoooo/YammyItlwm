// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The proven monitor lane's DMA operations; radio authority stays with each caller.
struct ItlListenerDma {
 struct Buffer {
  uint64_t commandAddress=0,scratchAddress=0;ItlIbss::Segment segments[18]={};unsigned count=0;
  const uint8_t *frame=nullptr;size_t length=0;uint8_t storage[2304]={};mbuf_t m=nullptr;
 };
 ItlIwm *hal;mbuf_t held=nullptr;uint8_t queueId=2,stationId=2;
 explicit ItlListenerDma(ItlIwm *h):hal(h){}
 const mbuf_t *older=nullptr;unsigned olderCount=0;
 bool canStage(unsigned slot,mbuf_t predecessor){
  if(slot>=IWM_TX_RING_COUNT)return false;
  auto &sc=hal->com;auto &q=sc.txq[queueId];auto &d=q.data[slot];
  const unsigned previous=(slot+IWM_TX_RING_COUNT-1)%IWM_TX_RING_COUNT;
  if(olderCount>ItlAwdl::PeerTxBa::MaxInFlight-2 || (olderCount && (!older || !predecessor || queueId!=19)))return false;
  const unsigned tail=(previous+IWM_TX_RING_COUNT-olderCount)%IWM_TX_RING_COUNT;
  for(unsigned i=0;i<olderCount;++i)
   if(!older[i] || q.data[(tail+i)%IWM_TX_RING_COUNT].m!=older[i])return false;
  const bool ownedTail=predecessor?
   q.queued==int(olderCount+1) && q.tail==int(tail) && q.data[previous].m==predecessor:
   q.queued==0 && q.tail==int(slot);
  return ownedTail && q.desc && q.cmd && sc.sched_dma.vaddr && q.cur==int(slot) &&
   !d.m && !d.in && !d.commandPending && d.map && d.cmd_paddr && d.scratch_paddr;
 }
 bool ringIdle(unsigned slot){return canStage(slot,nullptr);}
 unsigned prepare(const uint8_t *frame,size_t length,const uint8_t source[6],Buffer &b,mbuf_t predecessor=nullptr){
  if(!frame||length>sizeof(b.storage)||(length<40 && !(queueId==18 && ItlAwdl::baControl(frame,length))))return 100;
  if(held)return 101;
  if(memcmp(frame+10,source,6))return 102;
  const uint8_t bssid[]={0,0x25,0,0xff,0x94,0x73};if(memcmp(frame+16,bssid,6))return 103;
  memcpy(b.storage,frame,length);b.frame=b.storage;b.length=length;
  const uint32_t generation=uint32_t(hal->com.sc_generation);const uint64_t dma=hal->dmaEpoch;
  unsigned chunks=1;
  if(mbuf_allocpacket(MBUF_DONTWAIT,length,&chunks,&b.m)||!b.m)return 104;
  held=b.m;
  if(generation!=uint32_t(hal->com.sc_generation)||dma!=hal->dmaEpoch||hal->dmaDetaching)return 113;
  if(mbuf_next(b.m))return 105;
  if(mbuf_maxlen(b.m)<length)return 106;
  mbuf_setlen(b.m,length);mbuf_pkthdr_setlen(b.m,length);memcpy(mbuf_data(b.m),b.storage,length);mbuf_adj(b.m,24);
  if(mbuf_len(b.m)!=length-24||mbuf_pkthdr_len(b.m)!=length-24)return 107;
  auto &q=hal->com.txq[queueId];const unsigned slot=unsigned(q.cur);if(!canStage(slot,predecessor))return 108;
  auto &d=q.data[slot];IOPhysicalSegment segments[18];unsigned count=bus_dmamap_packet(d.map,b.m,segments,18,false);
  if(!count)return 109;
  if(count>18)return 110;
  b.commandAddress=d.cmd_paddr;b.scratchAddress=d.scratch_paddr;b.count=count;
  for(unsigned i=0;i<count;++i){if(segments[i].length>UINT32_MAX)return 111;b.segments[i]={segments[i].location,uint32_t(segments[i].length)};}
  __sync_synchronize();
  if(!d.map->dma.vaddr||d.map->dma.size<length-24||memcmp(d.map->dma.vaddr,b.storage+24,length-24))return 112;
  return 0;
 }
 bool replacePrepared(const uint8_t *frame,size_t length,Buffer &b){
  if(!frame || length!=b.length || length<40 || !b.m || held!=b.m || !ringIdle(unsigned(hal->com.txq[queueId].cur)) ||
     memcmp(frame+10,b.storage+10,12) || mbuf_len(b.m)!=length-24 || mbuf_pkthdr_len(b.m)!=length-24)return false;
  auto &d=hal->com.txq[queueId].data[hal->com.txq[queueId].cur];
  if(!d.map->dma.vaddr || d.map->dma.size<length-24 || memcmp(d.map->dma.vaddr,b.storage+24,length-24))return false;
  if(!memcmp(frame,b.storage,length))return true;
  // Same owned, unpublished mapping and length: refresh both mbuf and bounce bytes, never remap after START.
  memcpy(b.storage,frame,length);memcpy(mbuf_data(b.m),b.storage+24,length-24);
  memcpy(d.map->dma.vaddr,b.storage+24,length-24);__sync_synchronize();return true;
 }
 void discardBuffer(Buffer &b){auto m=b.m;b.m=nullptr;held=nullptr;if(m)mbuf_freem(m);}
 void stage(unsigned slot,Buffer &b,const iwm_device_cmd &command,const iwm_tfd &tfd,uint16_t scheduler){
  auto &sc=hal->com;auto &q=sc.txq[queueId];auto &d=q.data[slot];
  memcpy(&q.cmd[slot],&command,sizeof(command));memcpy(&q.desc[slot],&tfd,sizeof(tfd));
  d.m=b.m;d.in=nullptr;d.totlen=int(b.length)+(queueId==19?2:0);d.fc=htole16(queueId==19?0x88:ItlAwdl::dataLe16(b.storage));d.txrate=d.txmcs=0;memset(&d.info,0,sizeof(d.info));
  auto table=static_cast<iwm_agn_scd_bc_tbl*>(sc.sched_dma.vaddr);auto bc=htole16(scheduler);table[queueId].tfd_offset[slot]=bc;
  if(slot<IWM_TFD_QUEUE_SIZE_BC_DUP)table[queueId].tfd_offset[IWM_TFD_QUEUE_SIZE_MAX+slot]=bc;
  q.cur=(slot+1)%IWM_TX_RING_COUNT;++q.queued;__sync_synchronize();
 }
 void doorbell(){IWM_WRITE(&hal->com,IWM_HBUS_TARG_WRPTR,(queueId<<8)|hal->com.txq[queueId].cur);}
 bool matchingBatch(unsigned slot,const mbuf_t *members,unsigned count){
  const unsigned limit=queueId==19?ItlAwdl::PeerTxBa::MaxInFlight:2;
  if(slot>=IWM_TX_RING_COUNT || !count || count>limit || !held || members[0]!=held)return false;
  const auto &q=hal->com.txq[queueId];
  if(q.tail!=int(slot) || q.cur!=int((slot+count)%IWM_TX_RING_COUNT) || q.queued!=int(count))return false;
  for(unsigned i=0;i<count;++i)
   if(!members[i] || q.data[(slot+i)%IWM_TX_RING_COUNT].m!=members[i])return false;
  return true;
 }
 bool matching(unsigned slot,mbuf_t successor=nullptr){
  const mbuf_t members[]={held,successor};
  return (!successor || successor!=held) && matchingBatch(slot,members,successor?2:1);
 }
 bool reclaim(unsigned slot,uint8_t station,Buffer &b,mbuf_t successor=nullptr){
  const mbuf_t members[]={held,successor};
  return (!successor || successor!=held) && reclaimBatch(slot,station,b,members,successor?2:1);
 }
 bool reclaimBatch(unsigned slot,uint8_t station,Buffer &b,const mbuf_t *members,unsigned count){
  if(b.m!=held || !matchingBatch(slot,members,count))return false;
  auto &sc=hal->com;auto &q=sc.txq[queueId];
  hal->iwm_reset_sched(&sc,queueId,int(slot),station);--q.queued;q.tail=(slot+1)%IWM_TX_RING_COUNT;
  b.m=nullptr;held=nullptr;hal->iwm_txd_done(&sc,&q.data[slot]);return true;
 }
};
