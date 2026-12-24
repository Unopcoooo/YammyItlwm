// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "LinkIdentityAdvertisement.hpp"
namespace ItlAwdl {
// Reuse the calibrated IWM capability bytes, without the diagnostic hostname
// or empty service TLV. NativeMifService owns the system hostname and services.
enum class NativeLinkMode { Beta, SharedListener };
struct ListenerRxCaps {
 uint32_t vht=0;
 uint16_t rxMap=0xffff, txMap=0xffff;
 uint8_t ampdu=0;
 bool enabled()const{return (rxMap&3)!=3 && (txMap&3)!=3;}
 bool twoStreams()const{return ((rxMap>>2)&3)!=3;}
};
inline bool appendNativeLinkAdvertisement(uint8_t *frame,size_t capacity,size_t &used,uint8_t radioChannel,NativeLinkMode mode=NativeLinkMode::Beta,bool ht40=false,const ListenerRxCaps &caps={}){
 if(!frame||used!=kControlActionLength||used>capacity||
    (frame[30]!=0&&frame[30]!=3)||!actionUnicastAddress(frame+10))return false;
 // The shared listener publishes its data path even to peers that first hear a PSF.
 const bool includePath=frame[30]==3 || mode==NativeLinkMode::SharedListener;
 // Native peers require HT or VHT before caching a destination for unicast.
 const bool vht=mode==NativeLinkMode::SharedListener && ht40 && wide80First(radioChannel) && caps.enabled();
 const bool two=vht && caps.twoStreams();
 const size_t htBytes=sizeof(kLocalHtTlv)+unsigned(two);
 // TLV 12 defines bits for the three social channels. Other primaries use TLV 18.
 const unsigned social=radioChannel==6?1:radioChannel==44?2:radioChannel==149?4:0;
 const size_t pathBytes=social?15:13;
 const size_t extra=htBytes+(vht?17:0)+5+(includePath?3+pathBytes:0);
 if(capacity-used<extra)return false;
 size_t n=used;memcpy(frame+n,kLocalHtTlv,sizeof(kLocalHtTlv));
 if(vht){
  frame[n+7]=caps.ampdu;
  if(two){frame[n+1]=9;frame[n+9]=0xff;frame[n+11]=0;}
 }
 if(ht40 && mode==NativeLinkMode::SharedListener && radioChannel>14)frame[n+5]|=0x02; // HT Supported Channel Width Set
 n+=htBytes;
 if(vht){
  // AWDL 17 contains the complete 802.11 VHT Capabilities IE (191, length 12).
  frame[n++]=17;actionWrite16(frame+n,14);n+=2;frame[n++]=191;frame[n++]=12;
  actionWrite32(frame+n,caps.vht);n+=4;
  actionWrite16(frame+n,caps.rxMap);actionWrite16(frame+n+2,0);n+=4;
  actionWrite16(frame+n,caps.txMap);actionWrite16(frame+n+2,0);n+=4;
 }
 if(includePath){
  frame[n++]=12;actionWrite16(frame+n,pathBytes);n+=2;actionWrite16(frame+n,social?0x0304:0x0104);n+=2;
  frame[n++]='X';frame[n++]='0';frame[n++]=0;
  if(social){actionWrite16(frame+n,social);n+=2;}
  memcpy(frame+n,frame+10,6);n+=6;actionWrite16(frame+n,0);n+=2;
 }
 frame[n++]=21;actionWrite16(frame+n,2);n+=2;frame[n++]=0x34;frame[n++]=1;
 used=n;return true;
}
}
