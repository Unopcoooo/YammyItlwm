// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "NativeAbi.hpp"
#include <stdint.h>
namespace ItlAwdl {
// Global 20 MHz operating classes for the 2.4/5 GHz listener PHY.
inline uint8_t nativeOperatingClass(unsigned ch){
 if(ch>=1 && ch<=13)return 81;
 if(ch==14)return 82;
 if(ch>=36 && ch<=48 && !(ch%4))return 115;
 if(ch>=52 && ch<=64 && !(ch%4))return 118;
 if(ch>=100 && ch<=144 && !(ch%4))return 121;
 if(ch>=149 && ch<=177 && ch%4==1)return ch<=161?124:125;
 return 0;
}
// AWDL encodes the primary channel alongside operating class 128. A 20 MHz
// listener can use that primary while advertising its own actual width.
inline bool peerPrimaryCompatible(unsigned ch,unsigned operatingClass){
 const auto cls=nativeOperatingClass(ch);
 if(!cls)return false;
 if(operatingClass==128)
  return cls==115 || cls==118 || cls==121 || cls==124 || (cls==125 && ch<=177);
 return operatingClass==cls || (cls==124 && operatingClass==125);
}
constexpr uint8_t iwmWidth80=2;
// API46 RX chain word: preserve antenna selection and forced-chain policies.
inline uint32_t wideRxChains(uint32_t original){
 const auto antennas=(original>>1)&7u;
 const auto idle=(original>>10)&3u, active=(original>>12)&3u;
 if(!(antennas&(antennas-1)) || (original&0x43f1u) || !idle || idle>2 || !active || active>2)return original;
 return (original&~0x3c00u)|(2u<<10)|(2u<<12);
}
inline unsigned wide80First(unsigned ch){
 if(!peerPrimaryCompatible(ch,128))return 0;
 const unsigned base=ch>=149?149:ch>=100?100:36;
 return base+16*((ch-base)/16);
}
inline uint8_t wide80Ctrl(unsigned ch){
 // IWM API46: primary offsets -30, -10, +10, +30 MHz from the center.
 const uint8_t positions[]={1,0,4,5};
 return positions[(ch-wide80First(ch))/4%4];
}
// Sequoia's 400-byte sequence ioctl carries sixteen versioned records at +12.
inline bool nativeSharedSequenceValid(const uint8_t *p,unsigned size){
 using Seq=ItlAbi::Sequence24H32;
 if(!p||size!=Seq::Bytes||Seq::word(p)!=1||p[Seq::Count]!=Seq::Slots||p[Seq::Encoding]>1||
    p[Seq::Steps]!=3||p[Seq::Spare]||p[Seq::Fill]!=255)return false;
 for(unsigned i=0;i<Seq::Slots;++i){
  const auto r=Seq::entry(p,i);
  const unsigned version=Seq::word(r),ch=Seq::word(r+Seq::Channel),flags=Seq::word(r+Seq::Flags);
  // Native rejoin may use version zero for a populated infrastructure channel.
  if((version!=1 && !(version==0 && ch))||ch>255||flags>65535)return false;
  if(!ch){if(flags)return false;continue;}
  if(!nativeOperatingClass(ch)||(flags&0x18)!=(ch<=14?8u:16u)||(flags&~0xfffu))return false;
 }
 return true;
}
// A peer-only radio visit is not a start of the system's programmed AW.
inline bool nativeWindowMatches(const uint8_t *sequence,uint16_t aw,unsigned channel){
 using Seq=ItlAbi::Sequence24H32;
 if(!sequence)return false;
 if(!sequence[Seq::Count])return true; // No system sequence has been installed yet.
 const unsigned slot=(aw/(1u+sequence[Seq::Steps]))%sequence[Seq::Count];
 return slot<Seq::Slots && Seq::entry(sequence,slot)[Seq::Channel]==channel;
}
inline uint16_t nativeSharedSlotMask(const uint8_t *p,unsigned ch,uint16_t *idle=nullptr){
 if(idle)*idle=0;
 using Seq=ItlAbi::Sequence24H32;
 if(!p)return 0;
 if(!p[Seq::Version])return 0xffff; // No system request yet.
 uint16_t matching=0,occupied=0;
 for(unsigned i=0;i<Seq::Slots;++i){
  const unsigned channel=Seq::entry(p,i)[Seq::Channel];
  if(channel)occupied|=uint16_t(1u<<i);
  if(channel==ch)matching|=uint16_t(1u<<i);
 }
 // A regulatory fallback or peer-selected PHY still uses the system's occupied windows.
 if(idle)*idle=uint16_t(~occupied);
 return matching?matching:occupied;
}
struct NativeChannelMask {
 uint8_t bits[32]={};
 void set(unsigned ch,bool value){
  if(ch>=256)return;
  if(value)bits[ch/8]|=1u<<(ch%8);else bits[ch/8]&=~(1u<<(ch%8));
 }
 bool has(unsigned ch)const{return ch<256 && (bits[ch/8]&(1u<<(ch%8)));}
};
}
