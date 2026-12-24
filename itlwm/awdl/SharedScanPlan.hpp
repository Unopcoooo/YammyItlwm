// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>
#include <string.h>
namespace ItlAwdl {
// One host scan, split only at actual terminal firmware completions.
struct SharedScanPlan {
 uint8_t remaining[32]={},selected[32]={},ssid[32]={},channels[32]={};
 uint32_t generation=0,sequence=0,uid=0;
 uint64_t sliceDeadlineNs=0,receiveDeadlineNs=0;
 // Retain the request deadline across channel completions. A long transfer still
 // grants every new slice one schedule cycle, then lets the firmware scan it.
 uint32_t receiveDelayMs(uint64_t now,uint64_t lastService,uint64_t quietNs,uint64_t cycleNs,uint64_t requestBudgetNs){
  if(!sliceDeadlineNs)sliceDeadlineNs=now+cycleNs;
  if(!receiveDeadlineNs)receiveDeadlineNs=now+requestBudgetNs;
  if(!lastService || now<lastService || now-lastService>=quietNs)return 0;
  const uint64_t limit=receiveDeadlineNs>sliceDeadlineNs?receiveDeadlineNs:sliceDeadlineNs;
  if(now>=limit)return 0;
  const uint64_t remaining=quietNs-(now-lastService);
  const uint64_t wait=remaining<limit-now?remaining:limit-now;
  return uint32_t((wait+999999)/1000000);
 }
 uint8_t ssidLength=0;
 bool active=false,submitted=false,waiting=false,yield=false;
 bool requested=false,probes=false,restricted=false,background=false;
 static bool contains(const uint8_t *bits,unsigned ch){return ch&&ch<256&&(bits[ch/8]&(1u<<(ch%8)));}
 static void add(uint8_t *bits,unsigned ch){if(ch&&ch<256)bits[ch/8]|=uint8_t(1u<<(ch%8));}
 bool any()const{for(auto b:remaining)if(b)return true;return false;}
 void clear(){const auto serial=sequence;*this={};sequence=serial;}
 bool matches(uint32_t g,bool req,bool probe,bool restrictChannels,unsigned length,const uint8_t *name,const uint8_t *list)const{
  return active&&g==generation&&req==requested&&(!req||
   (probe==probes&&restrictChannels==restricted&&length==ssidLength&&
    (!length||!memcmp(name,ssid,length))&&(!restricted||!memcmp(list,channels,sizeof(channels)))));
 }
 bool begin(uint32_t g,const uint8_t *eligible,bool req,bool probe,bool restrictChannels,unsigned length,const uint8_t *name,const uint8_t *list){
  if(active||!g||!eligible||length>sizeof(ssid)||(length&&!name)||(restrictChannels&&!list))return false;
  clear();generation=g;requested=req;probes=probe;restricted=restrictChannels;ssidLength=uint8_t(length);
  if(length)memcpy(ssid,name,length);
  if(restrictChannels)memcpy(channels,list,sizeof(channels));
  memcpy(remaining,eligible,sizeof(remaining));remaining[0]&=0xfe;
  active=any();return active;
 }
 bool prepare(bool interleave){
  if(!active||submitted)return false;
  memset(selected,0,sizeof(selected));
  for(unsigned ch=1;ch<256;++ch)if(contains(remaining,ch)){
   add(selected,ch);if(interleave)break;
  }
  if(!any())return false;
  // Regular type stays 0. Reuse the empirically accepted 1..255 sequence encodings;
  // do not assume every bit above the API's sequence offset is accepted.
  sequence=(sequence+1)&0xff;if(!sequence)sequence=1;
  uid=sequence<<8;sliceDeadlineNs=0;waiting=false;yield=true;return true;
 }
 bool start(){if(!active||submitted||!uid||!yield)return false;submitted=true;return true;}
 bool passiveBackgroundSlice()const{return active&&submitted&&background&&!probes;}
 bool accepts(unsigned ch)const{return active&&contains(selected,ch);}
 bool complete(uint32_t completedUid){
  if(!active||!submitted||uid!=completedUid)return false;
  for(unsigned i=0;i<sizeof(remaining);++i)remaining[i]&=uint8_t(~selected[i]);
  submitted=false;yield=false;waiting=any();return true;
 }
};
}
