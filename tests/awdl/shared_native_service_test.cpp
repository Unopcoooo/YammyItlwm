#include <cassert>
#include <cstring>
#include <vector>
#include "NativeMifService.hpp"
#include "SelfControlAdvertisement.hpp"
#include "NativeLinkAdvertisement.hpp"
#include "ObservedPeerCapabilities.hpp"
#include "fixtures/native_mif_oob.hpp"
using namespace ItlAwdl;
int main(){
 NativeMifService primary;const uint64_t revision=invalidateOob();
 assert(primary.offer(nativeMifFixture,sizeof(nativeMifFixture),nativeMifFixtureIdentity,revision,9,5,100));
 const auto size=primary.size;assert(size&&size<=224&&primary.accepted==1);
 SelfControlInput input;memcpy(input.source,nativeMifFixtureIdentity,6);input.subtype=3;
 input.generation=input.currentGeneration=5;input.epochGp2=input.nowGp2=100;
 input.epochHostNs=input.nowHostNs=100;input.leaseEndNs=3000000100ULL;
 uint8_t frame[600];size_t used=0;SelfControlEvidence proof;
 assert(buildSelfControlAdvertisement(input,frame,sizeof(frame),used,proof)&&appendNativeLinkAdvertisement(frame,sizeof(frame),used,input.radioChannel));
 uint8_t sequence[400]={1,0,0,0,0,16,1,3,0,255};
 for(unsigned slot=0;slot<16;++slot)sequence[12+12*slot]=1;
 sequence[16]=149;sequence[20]=0x92;
 sequence[16+8*12]=6;sequence[20+8*12]=8;
 sequence[16+10*12]=157;sequence[20+10*12]=16;
 assert(nativeSharedSequenceValid(sequence,sizeof(sequence)));
 // Rejoin in Data + Infra Idle: native infra records can be version zero.
 uint8_t rejoin[400];
 memcpy(rejoin,sequence,sizeof(rejoin));
 const uint8_t requested[]={149,149,149,149,149,149,157,157,6,149,149,149,149,149,157,157};
 for(unsigned slot=0;slot<16;++slot){
  auto *record=rejoin+12+12*slot;
  record[0]=requested[slot]==157?0:1;
  record[4]=requested[slot];
  record[8]=requested[slot]==157?0x12:requested[slot]==6?8:16;
 }
 assert(nativeSharedSequenceValid(rejoin,sizeof(rejoin)));
 assert(nativeSharedSlotMask(rejoin,149)==0x3e3f);
 assert(nativeSharedSlotMask(rejoin,157)==0xc0c0);
 rejoin[12+6*12]=2;
 assert(!nativeSharedSequenceValid(rejoin,sizeof(rejoin)));
 rejoin[12+6*12]=0;
 rejoin[20+6*12]=8;
 assert(!nativeSharedSequenceValid(rejoin,sizeof(rejoin)));
 assert(!nativeSharedSequenceValid(sequence,399));
 assert(nativeSharedSlotMask(sequence,149)==1);
 assert(nativeSharedSlotMask(sequence,6)==256);
 assert(nativeSharedSlotMask(sequence,157)==1024);
 assert(nativeSharedSlotMask(sequence,44)==(1|256|1024));
 assert(!nativeWindowMatches(sequence,0,44) && !nativeWindowMatches(sequence,4,149));
 assert(nativeWindowMatches(sequence,0,149) && nativeWindowMatches(sequence,64,149));
 assert(nativeWindowMatches(sequence,32,6) && nativeWindowMatches(sequence,40,157));
 sequence[7]=1;assert(nativeWindowMatches(sequence,16,6));sequence[7]=3;
 for(unsigned subtype : {0u,3u}){
  auto selected=input;selected.radioChannel=157;selected.subtype=subtype;selected.wide80=true;
  selected.availableSlots=nativeSharedSlotMask(sequence,157);
  uint8_t projected[600];size_t count;
  assert(buildSelfControlAdvertisement(selected,projected,sizeof(projected),count,proof));
  for(unsigned base : {82u,125u})for(unsigned slot=0;slot<16;++slot){
   assert(projected[base+2*slot]==(slot==10?157:0));
   assert(projected[base+2*slot+1]==(slot==10?128:0));
  }
 }
 sequence[20]=8;assert(!nativeSharedSequenceValid(sequence,400));
 for(unsigned subtype : {0u,3u}){
  auto control=input;control.subtype=subtype;
  uint8_t beta[600],shared[600];size_t b=0,c=0;
  assert(buildSelfControlAdvertisement(control,beta,sizeof(beta),b,proof));
  memcpy(shared,beta,b);c=b;const auto start=b;
  assert(appendNativeLinkAdvertisement(beta,sizeof(beta),b,control.radioChannel));
  const auto needed=b+(subtype==0?18:0);
  assert(!appendNativeLinkAdvertisement(shared,needed-1,c,control.radioChannel,NativeLinkMode::SharedListener)&&c==start);
  assert(appendNativeLinkAdvertisement(shared,needed,c,control.radioChannel,NativeLinkMode::SharedListener)&&c==needed);
  assert(!memcmp(beta+start,kLocalHtTlv,sizeof(kLocalHtTlv)));
  const size_t path=start+sizeof(kLocalHtTlv);
  assert(!memcmp(shared,beta,path));
  assert(shared[path]==12);
  const size_t added=subtype==0?18:0;
  assert(!memcmp(shared+path+added,beta+path,c-path-added));
 }
 for(unsigned subtype : {0u,3u})for(unsigned ch : {6u,44u,149u,157u})for(bool wide : {false,true}){
  auto control=input;control.radioChannel=ch;control.subtype=subtype;
  uint8_t wire[600];size_t n=0;
  assert(buildSelfControlAdvertisement(control,wire,sizeof(wire),n,proof));
  const size_t at=n+sizeof(kLocalHtTlv);const unsigned mask=ch==6?1:ch==44?2:ch==149?4:0;
  assert(appendNativeLinkAdvertisement(wire,sizeof(wire),n,ch,NativeLinkMode::SharedListener,wide));
  ObservedPeerCapabilities advertised;
  assert(advertised.observe(wire,n,control.source,5,100));
  assert(advertised.ht==(wide && ch>14?0x0e:0x0c) && advertised.mcs==255 && advertised.ampdu==0x1c);
  assert(wire[at]==12&&dataLe16(wire+at+1)==(mask?15:13));
  assert(dataLe16(wire+at+3)==(mask?0x304:0x104));
  if(mask)assert(dataLe16(wire+at+8)==mask);
  assert(!memcmp(wire+at+(mask?10:8),control.source,6));
  assert(wire[at+(mask?18:16)]==21 && wire[82]==ch);
 }
 for(uint16_t map : {uint16_t(0xfffa),uint16_t(0xfffe)})for(unsigned ch : {6u,149u})for(unsigned subtype : {0u,3u}){
  ListenerRxCaps caps;caps.vht=0x01800030;caps.rxMap=map;caps.txMap=0xfffe;caps.ampdu=0x13;
  auto control=input;control.radioChannel=ch;control.subtype=subtype;
  uint8_t wire[600];size_t n=0;assert(buildSelfControlAdvertisement(control,wire,sizeof(wire),n,proof));
  const auto base=n;
  assert(appendNativeLinkAdvertisement(wire,sizeof(wire),n,ch,NativeLinkMode::SharedListener,ch==149,caps));
  ObservedPeerCapabilities ht;assert(ht.observe(wire,n,control.source,5,100));
  bool two=ch==149 && map==0xfffa;assert(ht.mcs==(two?65535u:255u));
  assert(ht.ampdu==(ch==149?0x13:0x1c));
  assert(ht.vhtRxMap==(ch==149?map:0xffff) && ht.receivesVhtTwo()==two);
  const size_t pos=base+sizeof(kLocalHtTlv)+unsigned(two);
  if(ch==6){assert(wire[pos]==12);continue;}
  assert(wire[pos]==17 && dataLe16(wire+pos+1)==14 && wire[pos+3]==191 && wire[pos+4]==12);
  assert(wire[pos+5]==0x30 && wire[pos+8]==1 && dataLe16(wire+pos+9)==map && dataLe16(wire+pos+13)==0xfffe);
  assert(wire[pos+17]==12);
  auto shortLength=base;assert(!appendNativeLinkAdvertisement(wire,n-1,shortLength,ch,NativeLinkMode::SharedListener,true,caps) && shortLength==base);
 }
 const auto base=used;assert(base==261);
 auto prepared=primary;auto copy=prepared;
 used=copy.take(frame,base,sizeof(frame),9,5,101);
 assert(used==base+size&&primary.size==size&&prepared.size==size&&copy.size==0);
 copy=prepared;assert(copy.take(frame,base,sizeof(frame),10,5,101)==base);
 copy=prepared;assert(copy.take(frame,base,sizeof(frame),9,6,101)==base);
 copy=prepared;assert(copy.take(frame,base,sizeof(frame),9,5,prepared.expires)==base);
 invalidateOob();copy=prepared;assert(copy.take(frame,base,sizeof(frame),9,5,102)==base);
 // A newer OS revision must survive cancellation of an older prepared frame.
 const auto newer=currentOobRevision();assert(primary.offer(nativeMifFixture,sizeof(nativeMifFixture),nativeMifFixtureIdentity,newer,9,5,103));
 assert(primary.revision!=prepared.revision&&primary.size==size&&primary.sent==0);
 uint8_t changed[6];memcpy(changed,nativeMifFixtureIdentity,6);changed[5]^=2;
 NativeMifService refused;assert(!refused.offer(nativeMifFixture,sizeof(nativeMifFixture),changed,newer,9,5,103));
 // Keep the actual native SUI/mask ahead of the service records.
 assert(primary.bytes[0]==6);
 const size_t paramBytes=3+dataLe16(primary.bytes+1);
 assert(paramBytes>=12&&paramBytes<=44);
 copy=primary;frame[30]=0;
 // With either frame arriving first, SUI and the same complete registration stay together.
 assert(copy.take(frame,40,40+paramBytes,9,5,104,true)==40);
 assert(copy.take(frame,40,sizeof(frame),9,5,104,true)==40+size);
 assert(!memcmp(frame+40,primary.bytes,size)&&copy.size==primary.size);
 uint8_t mif[600]={};mif[30]=3;
 assert(copy.take(mif,40,sizeof(mif),9,5,104,true)==40+size);
 assert(!memcmp(frame+40,mif+40,size));
 copy=primary;assert(copy.take(frame,40,sizeof(frame),9,5,104)==40);
 // Native empty-mask updates withdraw records but carry the new SUI.
 uint8_t empty[55];memcpy(empty,nativeMifFixture,43);
 const uint8_t clear[]={6,9,0,0,0,0,37,0,0,0,0,0};memcpy(empty+43,clear,sizeof(clear));
 NativeMifService withdrawn;const auto clearRevision=invalidateOob();
 assert(withdrawn.offer(empty,sizeof(empty),nativeMifFixtureIdentity,clearRevision,9,5,105));
 assert(withdrawn.size==12&&dataLe16(withdrawn.bytes+6)==37);
 copy=primary;frame[30]=3;assert(copy.take(frame,40,sizeof(frame),9,5,106,true)==40);
 copy=withdrawn;assert(copy.take(frame,40,sizeof(frame),9,5,106,true)==52);
 assert(!memcmp(frame+40,clear,sizeof(clear)));
 frame[30]=0;copy=withdrawn;
 assert(copy.take(frame,40,sizeof(frame),9,5,106,true)==52);
 assert(!memcmp(frame+40,clear,sizeof(clear)));
 empty[43+3+5]=1;
 assert(!withdrawn.offer(empty,sizeof(empty),nativeMifFixtureIdentity,invalidateOob(),9,5,107));
 std::vector<uint8_t> duplicate(nativeMifFixture,nativeMifFixture+sizeof(nativeMifFixture));
 duplicate.insert(duplicate.end(),clear,clear+sizeof(clear));
 assert(!withdrawn.offer(duplicate.data(),duplicate.size(),nativeMifFixtureIdentity,invalidateOob(),9,5,108));

}
