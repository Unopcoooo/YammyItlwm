// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "DataFrames.hpp"
#include "RawRxMetadata.hpp"
namespace ItlAwdl {
// Only correlation fields, never payload or addresses. Stage 0 is pre-DMA
// buffer replacement, 1/2 rejected/queued, 3/4 normalization/readiness failure,
// 5/6 BSD input success/error, 7 accepted via live BA, 8 rejected before decode for stale timing.
struct SharedRxTcpTrace {
 struct Row {uint64_t ns;uint32_t gp2,seq,ts,length;uint16_t port,status;uint8_t stage,channel,index,tcpFlags;};
 static_assert(sizeof(Row)==32,"TCP RX evidence ABI");
 static constexpr unsigned Capacity=512;
 Row rows[Capacity]={};
 struct Gap {Row before,after;};
 static constexpr unsigned GapCapacity=16;
 Gap gaps[GapCapacity]={};
 Row previous[2]={};
 uint32_t gapTotal=0;
 void noteGap(const Row &r){
  if((r.stage!=0 && r.stage!=2 && r.stage!=7) || !r.length)return;
  auto &last=previous[r.stage!=0];
  if(last.ns && r.port==last.port && r.ns>=last.ns && r.ns-last.ns>=65536000ULL)
   gaps[gapTotal++%GapCapacity]={last,r};
  last=r;
 }
 static constexpr unsigned ExceptionCapacity=64;
 Row exceptions[ExceptionCapacity]={};
 uint32_t total=0,exceptionTotal=0,expiryReleased=0,expiryRuns=0,expiryMissing=0;
 void append(const uint8_t *f,size_t n,size_t pad,const uint8_t *local,
             const RawRxMetadata &m,uint64_t ns,uint8_t stage,uint16_t companionPort=0){
  if(!f||n<24||!local||memcmp(f+4,local,6)||(f[0]!=8&&f[0]!=0x88)||(f[1]&0xc7))return;
  size_t h=(f[0]==0x88?26:24)+pad;
  const uint8_t outer[]={0xaa,0xaa,3,0,0,0};
  if(n>=h+8&&f[0]==0x88&&!memcmp(f+h,outer,sizeof(outer)))h+=8;
  const uint8_t llc[]={0xaa,0xaa,3,0,0x17,0xf2,8,0,3,4};
  if(n<h+76||memcmp(f+h,llc,sizeof(llc))||dataBe16(f+h+14)!=0x86dd)return;
  appendTcp(f+h+16,n-h-16,m,ns,stage,companionPort);
 }
 void appendTcp(const uint8_t *ip,size_t n,const RawRxMetadata &m,uint64_t ns,uint8_t stage,uint16_t companionPort=0){
  if(n<60||!dataIpv6(ip,n)||ip[6]!=6||ip[24]==0xff)return;
  const auto tcp=ip+40;
  const unsigned length=dataBe16(ip+4),header=(tcp[12]>>4)*4;
  const unsigned src=dataBe16(tcp),dst=dataBe16(tcp+2);
  const bool handshake=(tcp[13]&7)!=0; // FIN, SYN or RST
  const bool companion=companionPort && dst==companionPort;
  if(header<20 || header>length || (!companion && dst!=8770 && src!=8770))return;
  if(!handshake && header==length)return;
  if(!handshake && !companion && (dst!=8770 || stage==5 || stage==6))return;
  uint32_t ts=0;
  for(unsigned i=20;i<header;){
   const auto op=tcp[i];if(!op)break;if(op==1){++i;continue;}
   if(i+1>=header||tcp[i+1]<2||tcp[i+1]>header-i)break;
   if(op==8&&tcp[i+1]==10){ts=(uint32_t(dataBe16(tcp+i+2))<<16)|dataBe16(tcp+i+4);break;}
   i+=tcp[i+1];
  }
  auto &row=rows[total++%Capacity];
  row={ns,m.gp2,(uint32_t(dataBe16(tcp+4))<<16)|dataBe16(tcp+6),ts,
    length-header,uint16_t(companion||dst==8770?src:dst),uint16_t(m.status),stage,uint8_t(m.channel),uint8_t(m.macPhyIndex),tcp[13]};
  if(dst==8770)noteGap(row);
  if(stage==7||stage==8)exceptions[exceptionTotal++%ExceptionCapacity]=row;
 }
};
// The shared quarantine runs before the ordinary IWM PAD/A-MSDU fixups.
// Copy, never edit RX DMA; apply only the same unencrypted 3-address fixups.
inline bool sharedDataRx(const void *wire,size_t bytes,const RawRxMetadata &m,
                         uint8_t *out,size_t capacity,size_t &used){
 used=0;
 if(!wire||!out||m.api!=2||!m.descriptorValid||!m.lengthValid||!m.statusValid||
    (m.status&3)!=3||(m.status&0x700)||bytes<48||m.length>bytes-48||m.length<80)return false;
 const auto raw=static_cast<const uint8_t*>(wire);const auto frame=raw+48;
 if((frame[0]!=8&&frame[0]!=0x88)||frame[1]&0xc7||(dataLe16(frame+22)&15))return false;
 const bool qos=frame[0]==0x88,pad=raw[3]&0x20,amsdu=raw[3]&0x40;
 const size_t header=qos?26:24,skip=pad?2:0;
 if(amsdu&&!qos)return false;
 if(m.length<header+skip+56||m.length-skip>kAwdlDataMax+10||capacity<m.length-skip||
    dataOverlap(raw,bytes,out,m.length-skip))return false;
 memcpy(out,frame,header);memcpy(out+header,frame+header+skip,m.length-header-skip);
 if(amsdu){out[24]&=~uint8_t(0x80);for(unsigned i=0;i<3;++i){auto b=out[16+i];out[16+i]=out[21-i];out[21-i]=b;}}
 const uint8_t bssid[]={0,0x25,0,0xff,0x94,0x73};
 // EOSP and the ACK-policy bits do not change the QoS header or payload layout.
 if(qos)out[24]&=~uint8_t(0x70);
 if(memcmp(out+16,bssid,6)||(qos&&(dataLe16(out+24)&~uint16_t(7))))return false;
 used=m.length-skip;return true;
}
}
