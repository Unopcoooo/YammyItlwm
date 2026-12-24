// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "ListenerHtRate.hpp"
#include "PeerRxBa.hpp"
#include "Descriptor.hpp"
#include "MdnsMulticast.hpp"
namespace ItlIbss {
constexpr unsigned kListenerTxLifetimeUs=2000;
constexpr unsigned kListenerBulkLifetimeUs=4000; // Match the exclusive Beta's IWM unicast budget.
inline void listenerBulkRetry(iwm_device_cmd &command,unsigned lifetimeUs=kListenerBulkLifetimeUs) {
 auto &tx=*reinterpret_cast<iwm_tx_cmd*>(command.data);
 txLe32(&tx.life_time,lifetimeUs);
 tx.data_retry_limit=IWM_DEFAULT_TX_RETRY;
 tx.rts_retry_limit=IWM_RTS_DFAULT_RETRY_LIMIT;
}
inline bool listenerReservation(const Reservation &r){
 return r.valid()&&r.mac==1&&r.phy==1&&r.tsf==1&&r.mcastSta==3&&r.bcastSta==4;
}
// API 46 legacy OFDM PLCP values.
enum class ListenerOfdmRate : uint16_t { Mbps6=13, Mbps12=5, Mbps24=9 };
inline ListenerOfdmRate listenerOfdmRate(bool nativeData,unsigned channel,const uint8_t *frame,size_t length){
 if(nativeData && channel>14 && ItlAwdl::dataPlainFrameValid(frame,length) && ItlAwdl::dataUnicast(frame+4))
  return ListenerOfdmRate::Mbps24;
 return ListenerOfdmRate::Mbps6;
}
// Shared construction keeps the monitor and CAB paths on the same DMA checks.
inline bool monitorStationDescriptor(bool mdns,uint8_t station,uint8_t queue,const uint8_t *frame,size_t length,
 uint64_t commandAddress,uint64_t scratchAddress,const Segment *segments,unsigned count,
 unsigned slot,uint8_t antenna,unsigned priority,unsigned lifetime,iwm_device_cmd &command,iwm_tfd &tfd,uint16_t &scheduler,
 ListenerOfdmRate rate=ListenerOfdmRate::Mbps6,bool ack=false,int sequence=-1){
 const bool ba=station==5 && queue==18 && ack && !mdns && ItlAwdl::baControl(frame,length);
 if(station>=16||queue>=32||!frame||(length<40&&!ba)||length>2304||(antenna!=1&&antenna!=2&&antenna!=4)||priority>3)return false;
 const uint8_t bssid[]={0,0x25,0,0xff,0x94,0x73};
 if(mdns&&(!lifetime||lifetime>2000||!ItlAwdl::mdnsMulticastFrame(frame,length)))return false;
 const bool action=frame[0]==0xd0&&!frame[1]&&length>=40&&frame[24]==127&&
  !memcmp(frame+25,"\x00\x17\xf2\x08\x10",5)&&(frame[30]==0||frame[30]==3);
 if(!ItlAwdl::dataUnicast(frame+10)||memcmp(frame+16,bssid,6)||
    (!action&&!ba&&!ItlAwdl::dataPlainFrameValid(frame,length))||
    !descriptorBuffersValid(length,commandAddress,scratchAddress,segments,count,slot,sizeof(command.data)))return false;
 const bool umi=action && !mdns && station==2 && queue==2 && ack && length>40 &&
  frame[30]==3 && ItlAwdl::dataUnicast(frame+4) && rate==ListenerOfdmRate::Mbps6;
 if(action && !umi){for(unsigned i=4;i<10;++i)if(frame[i]!=255)return false;}
 const bool ht=ItlAwdl::listenerSisoHt(uint16_t(rate));
 const bool qos=queue==19;
 if(qos && (station!=5 || !ht || !ack || sequence<0 || sequence>=4096 || (unsigned(sequence)&255)!=slot))return false;
 if(!qos && sequence!=-1)return false;
 if(ht && !ack)return false;
 if(ht && length<1024){
  // The live agreement is checked by selectDataLane. Validate the plain
  // AWDL/IPv6/TCP wire image independently before adding the QoS header.
  if(!qos || action || length<=100 || frame[46]!=6 || ItlAwdl::dataBe16(frame+82)!=8770 ||
     (frame[93]&0x37)!=0x10)return false;
  const unsigned header=(frame[92]>>4)*4u;
  if(header<20 || header>=length-80)return false;
 }
 if(!ht && rate!=ListenerOfdmRate::Mbps6 && rate!=ListenerOfdmRate::Mbps12 && rate!=ListenerOfdmRate::Mbps24)return false;
 if((ack || rate!=ListenerOfdmRate::Mbps6) && (mdns || (action && !umi) || !ItlAwdl::dataUnicast(frame+4)))return false;
 if(ItlAwdl::dataOverlap(frame,length,reinterpret_cast<const uint8_t*>(&command),sizeof(command))||
    ItlAwdl::dataOverlap(frame,length,reinterpret_cast<const uint8_t*>(&tfd),sizeof(tfd))||
    ItlAwdl::dataOverlap(reinterpret_cast<const uint8_t*>(segments),count*sizeof(Segment),reinterpret_cast<const uint8_t*>(&command),sizeof(command))||
    ItlAwdl::dataOverlap(reinterpret_cast<const uint8_t*>(segments),count*sizeof(Segment),reinterpret_cast<const uint8_t*>(&tfd),sizeof(tfd)))return false;
 if(dmaOverlap(commandAddress,sizeof(command),scratchAddress,4)&&scratchAddress!=commandAddress+sizeof(iwm_cmd_header)+offsetof(iwm_tx_cmd,scratch))return false;
 memset(&command,0,sizeof(command));memset(&tfd,0,sizeof(tfd));
 command.hdr.code=IWM_TX_CMD;command.hdr.qid=queue;command.hdr.idx=uint8_t(slot);
 auto tx=reinterpret_cast<iwm_tx_cmd*>(command.data);txLe16(&tx->len,uint16_t(length));tx->sta_id=station;tx->tid_tspec=(action||ba)?8:0;
 txLe32(&tx->tx_flags,IWM_TX_CMD_FLG_SEQ_CTL|(ack?IWM_TX_CMD_FLG_ACK:0)|(priority<<IWM_TX_CMD_FLG_BT_PRIO_POS));
 txLe32(&tx->rate_n_flags,uint32_t(rate)|(uint32_t(antenna)<<14));txLe32(&tx->life_time,mdns?lifetime:kListenerTxLifetimeUs);
 tx->data_retry_limit=tx->rts_retry_limit=1;txLe32(&tx->dram_lsb_ptr,uint32_t(scratchAddress));tx->dram_msb_ptr=uint8_t(scratchAddress>>32);
 memcpy(command.data+sizeof(*tx),frame,24);
 if(qos){
  auto header=command.data+sizeof(*tx);header[0]=0x88;txLe16(header+22,uint16_t(sequence<<4));
  txLe16(header+24,0);txLe16(&tx->len,uint16_t(length+2));
  txLe32(&tx->tx_flags,IWM_TX_CMD_FLG_STA_RATE|IWM_TX_CMD_FLG_MH_PAD|IWM_TX_CMD_FLG_ACK|(priority<<IWM_TX_CMD_FLG_BT_PRIO_POS));
  txLe16(&tx->offload_assist,IWM_TX_CMD_OFFLD_PAD);
 }
 const unsigned tail=(sizeof(iwm_cmd_header)+sizeof(*tx)+(qos?26:24)-20+3)&~3u;
 tfd.num_tbs=uint8_t(2+count);transferBuffer(tfd.tbs[0],commandAddress,20);transferBuffer(tfd.tbs[1],commandAddress+20,tail);
 for(unsigned i=0;i<count;++i)transferBuffer(tfd.tbs[i+2],segments[i].address,segments[i].length);
 scheduler=ItlAwdl::auxUnencryptedSchedulerEntry(uint16_t(length+(qos?2:0)),station);return true;
}
inline bool listenerOrMdnsDescriptor(bool mdns,const Reservation &r,const uint8_t *frame,size_t length,
 uint64_t commandAddress,uint64_t scratchAddress,const Segment *segments,unsigned count,
 unsigned slot,uint8_t antenna,unsigned priority,unsigned lifetime,iwm_device_cmd &command,iwm_tfd &tfd,uint16_t &scheduler){
 if(!listenerReservation(r))return false;
 return monitorStationDescriptor(mdns,r.mcastSta,mdns?r.mcastQueue:2,frame,length,commandAddress,scratchAddress,
  segments,count,slot,antenna,priority,lifetime,command,tfd,scheduler);
}
inline bool listenerDescriptor(const Reservation &r,const uint8_t *frame,size_t length,
 uint64_t commandAddress,uint64_t scratchAddress,const Segment *segments,unsigned count,
 unsigned slot,uint8_t antenna,unsigned priority,unsigned lifetime,iwm_device_cmd &command,iwm_tfd &tfd,uint16_t &scheduler){
 return listenerOrMdnsDescriptor(false,r,frame,length,commandAddress,scratchAddress,segments,count,slot,antenna,priority,lifetime,command,tfd,scheduler);
}
// IBSS data uses the multicast station and CAB queue; management stays on bcastSta.
inline bool mdnsDescriptor(const Reservation &r,const uint8_t *frame,size_t length,
 uint64_t commandAddress,uint64_t scratchAddress,const Segment *segments,unsigned count,
 unsigned slot,uint8_t antenna,unsigned priority,unsigned lifetime,iwm_device_cmd &command,iwm_tfd &tfd,uint16_t &scheduler){
 return listenerOrMdnsDescriptor(true,r,frame,length,commandAddress,scratchAddress,segments,count,slot,antenna,priority,lifetime,command,tfd,scheduler);
}

}
