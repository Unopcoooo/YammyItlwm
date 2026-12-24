#include <cassert>
#include <cstring>
#include <cstdio>
#include <initializer_list>
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "coexistence-native-abi.hpp"
#pragma clang diagnostic pop
#include "SharedControlSession.hpp"
#include "SharedManagementTx.hpp"
using namespace ItlP2p;
int main(){
 {SharedControlSession session;uint8_t wire[48]={};wire[10]=2;
  session.recordWitness(wire,sizeof(wire),123,456,0,0);
  session.captureWitness(42,2,0);assert(!session.submittedWitness.bytes);
  session.captureWitness(42,2,0,false);assert(session.submittedWitness.bytes==sizeof(wire));
  assert(session.submittedWitness.uid==0 && session.submittedWitness.fragment==0 && session.submittedWitness.gp2==123);
 }

 {SharedControlSession session;
  for(unsigned uid:{1027u,3331u,0u}){
   session.resetWarmupAdmission();assert(session.deferWarmupToNextEvent(uid,1));
   assert(session.deferWarmupToNextEvent(uid,2)); // Actual C37 warmups incorrectly entered here.
   assert(session.deferWarmupToNextEvent(uid+1,2));assert(session.deferWarmupToNextEvent(uid+1,0));
   assert(!session.deferWarmupToNextEvent(uid+2,1));
  }
  session.resetWarmupAdmission();assert(session.deferWarmupToNextEvent(42,0)); // Eligible during a fragment gap.
  assert(!session.deferWarmupToNextEvent(43,1));
  session.resetWarmupAdmission();assert(session.deferWarmupToNextEvent(43,1)); // Model invalidation requires a new eligibility point.
  assert(session.deferWarmupToNextEvent(43,2) && !session.deferWarmupToNextEvent(44,1));
 }


 {SharedControlSession session;uint8_t rx[2304]={};rx[10]=2;rx[23]=17;
  session.recordWitness(rx,sizeof(rx),123,456,10,2);rx[23]=99;
  session.captureWitness(10,2,123);assert(session.submittedWitness.bytes==2304 && session.submittedWitness.wire[23]==17);
  session.count=1;session.captureWitness(10,2,123);assert(session.frames[0].witness.wire[23]==17);
  session.captureWitness(10,3,123);assert(!session.submittedWitness.bytes && !session.frames[0].witness.bytes);
  session.captureWitness(11,2,123);assert(!session.submittedWitness.bytes);
  session.captureWitness(10,2,124);assert(!session.submittedWitness.bytes);
  session.recordWitness(rx,sizeof(rx),123,456,0,2);session.captureWitness(0,2,123);assert(session.submittedWitness.bytes==sizeof(rx));
  session.recordWitness(rx,sizeof(rx)+1,123,456,10,2);session.captureWitness(10,2,123);assert(!session.submittedWitness.bytes);
 }

 const uint8_t own[6]={2,0,0,0,0,1},peer[6]={2,0,0,0,0,2};
 SharedMacResources::Ticket t;t.serial=1;t.generation=6;t.dmaEpoch=9;t.separate=true;t.role=2;
 for(unsigned failure=0;failure<10;++failure){
  SharedControlSession session;const uint64_t now=1000000000ULL;uint8_t wire[40];
  assert(session.open(t,own,now) && ItlAwdl::buildAuxTxProbe(own,100000,wire));
  assert(session.beginWarmup(wire,now));assert(!session.beginWarmup(wire,now));
  SharedManagementTx e;e.frameBytes=40;e.owner.generation=6;e.dma=9;e.reclaimed=1;e.status=1;
  e.residencyEventScope=1;e.residencyUid=42;e.residencyFragment=1;e.residencyCompletion=1;e.residencyReceiveRequired=0;
  e.submittedNs=now;e.completedNs=now+36000000;
  switch(failure){case 1:e.owner.pending=true;break;case 2:++e.owner.generation;break;case 3:++e.dma;break;
   case 4:e.status=142;break;case 5:e.residencyCompletion=0;break;case 6:e.residencyRevoked=1;break;
   case 7:e.reclaimed=0;break;case 8:e.error=124;break;case 9:e.residencyEventScope=0;break;}
  assert(session.completeWarmup(e)==(failure==0));assert(session.warmupDone==(failure==0));
  assert(!session.count && !session.schedule.submitted && !session.close());
  assert(session.open(t,own,now) && !session.warmupDone && !session.warmup.bytes);
 }
 SharedControlSession s;const uint64_t start=1000000000ULL;assert(s.open(t,own,start));assert(!s.open(t,own,start));
 uint8_t wire[ItlAwdl::kLinkIdentityLength];size_t bytes=123;ItlAwdl::FixedControlView proof;
 assert(!s.build(6,9,100000,start,start,own,wire,sizeof(wire),bytes,proof) && !bytes); // No invented sync source.
 ItlAwdl::SelfControlInput in;memcpy(in.source,peer,6);in.generation=in.currentGeneration=6;
 in.epochHostNs=in.nowHostNs=start;in.epochGp2=in.nowGp2=100000;in.leaseEndNs=start+9000000000ULL;in.subtype=3;in.selfMetric=600;
 uint8_t advert[ItlAwdl::kLinkIdentityLength];size_t n=0;assert(ItlAwdl::buildLinkIdentity(in,advert,sizeof(advert),n));
 assert(!s.observe(advert,n,6,10,100000,start));assert(!s.observe(advert,n,7,9,100000,start));
 advert[30]=0;assert(s.observe(advert,n,6,9,100000,start));assert(!s.build(6,9,100000,start,start,own,wire,sizeof(wire),bytes,proof));
 advert[30]=3;assert(s.observe(advert,n,6,9,100000,start));
 uint32_t why=99;
 assert(!s.build(7,9,100000,start,start,own,wire,sizeof(wire),bytes,proof,&why) && why==1);
 assert(!s.build(6,9,102001,start,start+2000001,own,wire,sizeof(wire),bytes,proof,&why) && why==3);
 assert(!s.build(6,9,600001,start+500001000ULL,start+500001000ULL,own,wire,sizeof(wire),bytes,proof,&why) && why==5);
 assert(!s.build(6,9,3100000,start+3000000000ULL,start+3000000000ULL,own,wire,sizeof(wire),bytes,proof,&why) && why==4);
 assert(!s.build(6,9,100000,start,start,own,wire,1,bytes,proof,&why) && why==8);
 assert(s.build(6,9,100000,start,start,own,wire,sizeof(wire),bytes,proof,&why) && why==0);
 {
  auto wide=s;wide.nativeIdentity=true;wide.radioChannel=149;wide.wide80=true;
  assert(wide.build(6,9,100000,start,start,own,wire,sizeof(wire),bytes,proof));
  ItlAwdl::Advertisement a;assert(ItlAwdl::decodeAdvertisement(wire,bytes,a)==ItlAwdl::AdvertisementResult::Valid);
  bool path=false,ht=false;
  for(size_t pos=40;pos+3<=bytes;){
   const auto length=ItlAwdl::syncRead16(wire+pos+1);
   assert(pos+3+length<=bytes);
   if(wire[pos]==7){assert(length+3==sizeof(ItlAwdl::kLocalHtTlv));ht=!memcmp(wire+pos,ItlAwdl::kLocalHtTlv,length+3);}
   if(wire[pos]==12)path=true;
   pos+=3+length;
  }
  assert(path && ht);
  assert(a.sync.nextChannel==149 && a.channels.count==16);
  for(unsigned i=0;i<a.channels.count;++i)assert(a.channels.entries[i].channel==149 && a.channels.entries[i].auxiliary==128);
 }
 bool psf=false,mif=false;
 for(unsigned step=0;step<300;++step){const auto now=start+uint64_t(step)*10000000ULL;const uint32_t gp2=100000+step*10000;
  // Real producer input refreshed with coherent GP2/host time; no model fixture bypass.
  in.nowGp2=gp2;in.nowHostNs=now;assert(ItlAwdl::buildLinkIdentity(in,advert,sizeof(advert),n));assert(s.observe(advert,n,6,9,gp2,now));
  if(!s.build(6,9,gp2,now,now,own,wire,sizeof(wire),bytes,proof))continue;
  ItlAwdl::Advertisement a;assert(ItlAwdl::decodeAdvertisement(wire,bytes,a)==ItlAwdl::AdvertisementResult::Valid);
  assert(!memcmp(a.sender,own,6) && !memcmp(a.election.masterAddress,peer,6));
  assert(bytes==(wire[30]==0?ItlAwdl::kPeriodicPsfLength:ItlAwdl::kLinkIdentityLength));
  psf|=wire[30]==0;mif|=wire[30]==3;assert(s.publish(wire,bytes,proof,now));assert(!s.publish(wire,bytes,proof,now));
  SharedManagementTx e;e.frameBytes=uint16_t(bytes);e.owner.generation=6;e.dma=9;e.reclaimed=1;e.status=1;e.owner.index=step&255;e.submittedNs=now;e.completedNs=now+1000;
  assert(s.complete(e));assert(!s.complete(e));
 }
 assert(s.count==8 && psf && mif && s.schedule.completed==8);
 assert(!s.build(6,9,4100000,start+4000000000ULL,start+4000000000ULL,own,wire,sizeof(wire),bytes,proof));
 assert(s.close() && !s.active && !s.observe(advert,n,6,9,100000,start));
 assert(s.open(t,own,start));assert(!s.build(6,10,100000,start,start,own,wire,sizeof(wire),bytes,proof));assert(!s.close());
 assert(s.open(t,own,start));assert(s.observe(advert,n,6,9,100000,start));
 assert(!s.build(6,9,600001,start+500001000ULL,start+500001000ULL,own,wire,sizeof(wire),bytes,proof)); // stale follower
 assert(!s.build(6,9,100000,start,start+2000001,own,wire,sizeof(wire),bytes,proof)); // slow GP2 sample
 in.nowGp2=3100000;in.nowHostNs=start+3000000000ULL;
 assert(ItlAwdl::buildLinkIdentity(in,advert,sizeof(advert),n));assert(s.observe(advert,n,6,9,3100000,in.nowHostNs));
 assert(s.model.view(6,3100000,in.nowHostNs,proof));
 assert(!s.build(6,9,3100000,in.nowHostNs,in.nowHostNs,own,wire,sizeof(wire),bytes,proof)); // quiet residency tail
 for(unsigned failure=0;failure<7;++failure){
  s.close();assert(s.open(t,own,start));in.nowGp2=100000;in.nowHostNs=start;
  assert(ItlAwdl::buildLinkIdentity(in,advert,sizeof(advert),n));assert(s.observe(advert,n,6,9,100000,start));
  assert(s.build(6,9,100000,start,start,own,wire,sizeof(wire),bytes,proof));assert(s.publish(wire,bytes,proof,start));
  SharedManagementTx e;e.frameBytes=uint16_t(bytes);e.owner.generation=6;e.dma=9;e.reclaimed=1;e.status=1;e.submittedNs=start;e.completedNs=start+1000;
  switch(failure){case 0:e.frameBytes=40;break;case 1:++e.owner.generation;break;case 2:++e.dma;break;case 3:--e.submittedNs;break;case 4:e.owner.pending=true;break;case 5:e.error=124;break;case 6:e.reclaimed=0;break;}
  assert(!s.complete(e));assert(s.schedule.stopped && !s.close());
 }
 {uint8_t large[700];memset(large,0x5a,sizeof(large));s.recordMif(large,sizeof(large),1,0,36,0,100000,start);
  assert(s.mifReceipts[0].bytes==700&&s.mifReceipts[0].copied==512&&!memcmp(s.mifReceipts[0].wire,large,512));
  s.mifRejected=UINT32_MAX;s.recordMif(large,sizeof(large),0,1,44,0,100000,start);assert(s.mifRejected==UINT32_MAX&&s.mifReceipts[2].reason==1);}
 puts("PASS shared control session: real follower MIF/version admission, coherent epochs, PSF/MIF builders, eight-frame bound, one pending, no-source/stale/slow-sample refusal and quiet tail");
}
