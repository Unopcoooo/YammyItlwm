#include <cassert>
#include <cstdio>
#include <cstring>
#include "coexistence-native-abi.hpp"
#include "SharedNativeDiscovery.hpp"
using namespace ItlAwdl;
static void reopenIdleQuic(){
 const uint8_t local[]={2,1,2,3,4,5},peer[]={2,3,4,5,6,7};
 const uint64_t before=1000000000ULL,after=before+36788000000ULL;
 SharedNativeDiscovery radio;
 radio.active=radio.systemManaged=true;radio.ticket.generation=5;radio.epoch=1;radio.modelEpoch=2;
 NativeDiscoverySession registration;
 registration.open=registration.sharedBsd=true;registration.epoch=1;registration.generation=5;
 auto &entry=registration.peers[0];entry.prepared=entry.published=true;
 entry.key.generation=5;entry.key.epoch=2;memcpy(entry.key.mac,peer,6);nativePeerIpv6FromMac(peer,entry.key.ip);
 NativeDiscoverySession::Packet outgoing;outgoing.length=1262;
 uint8_t incoming[101]={};
 auto datagram=[&](uint8_t *b,size_t n,bool rx){
  memcpy(b,rx?local:peer,6);memcpy(b+6,rx?peer:local,6);b[12]=0x86;b[13]=0xdd;b[14]=0x60;
  nativePeerIpv6FromMac(b+6,b+22);nativePeerIpv6FromMac(b,b+38);b[18]=b[58]=uint8_t((n-54)>>8);b[19]=b[59]=uint8_t(n-54);b[20]=17;
  b[54]=rx?0xda:0xc6;b[55]=rx?0x4f:0x8a;b[56]=rx?0xc6:0xda;b[57]=rx?0x8a:0x4f;b[61]=1;b[62]=0x40;
 };
 datagram(outgoing.bytes,outgoing.length,false);datagram(incoming,sizeof(incoming),true);
 RawRxMetadata meta={};meta.channel=149;
 auto &f=radio.transferFlows[0];f.at=before;f.quic=f.quicLocalSeen=true;f.quicReplyNs=before;
 f.bytes=f.uploadAckBytes=radio.BulkTransferBytes;f.ports=radio.quicPorts(outgoing.bytes,false);
 memcpy(f.peer,peer,6);memcpy(radio.transferPeer,peer,6);radio.transferAtNs=before;
 radio.transferRate.wideMcs=0;f.comparison.homeBytes=30000;radio.alternateLastRxNs=before;
 auto rx=[&](uint64_t now){radio.noteTransferPacket(incoming,sizeof(incoming),true,now,&meta,0,&registration);};
 auto tx=[&](uint64_t now){radio.noteTransferPacket(outgoing.bytes,outgoing.length,false,now);};
 assert(radio.confirmedUpload(outgoing.bytes,outgoing.length,before));
 tx(after);assert(f.at==before);
 ++incoming[55];rx(after);--incoming[55];assert(f.at==before);
 ++incoming[11];rx(after);--incoming[11];assert(f.at==before);
 entry.published=false;rx(after);entry.published=true;assert(f.at==before);
 ++entry.key.epoch;rx(after);--entry.key.epoch;assert(f.at==before);
 ++registration.generation;rx(after);--registration.generation;assert(f.at==before);
 radio.transferAtNs=after;++radio.transferPeer[5];rx(after);--radio.transferPeer[5];radio.transferAtNs=before;assert(f.at==before);
 f.quicReplyNs=0;rx(after);assert(f.at==before);f.quicReplyNs=before;
 radio.noteTransferPacket(incoming,sizeof(incoming),true,after);assert(f.at==before);
 rx(after);assert(f.at==after && f.bytes==0 && f.uploadAckBytes==0 && !f.comparison.homeBytes);
 assert(radio.transferRate.wideMcs==4 && !radio.alternateLastRxNs && !radio.transferRecent(after));
 for(unsigned i=0;i<20;++i){tx(after+1);radio.noteUploadAck(outgoing,after+1);}
 assert(!radio.knownQuicFlow(outgoing.bytes,after+1) && !radio.confirmedUpload(outgoing.bytes,outgoing.length,after+1));
 radio.noteTransferPacket(incoming,sizeof(incoming),true,after+2);
 assert(!radio.knownQuicFlow(outgoing.bytes,after+2));
 rx(after+2);assert(radio.knownQuicFlow(outgoing.bytes,after+2) && !radio.confirmedUpload(outgoing.bytes,outgoing.length,after+2));
 for(unsigned i=0;i<32;++i){tx(after+3);radio.noteUploadAck(outgoing,after+3);}
 assert(radio.confirmedUpload(outgoing.bytes,outgoing.length,after+3));
 radio.forgetPeerFlows(peer);
 rx(after+40000000000ULL);assert(!f.at && !f.ports && !radio.transferAtNs);
 // C275: a live Initial and peer response, then concurrent 8770 TLS records.
 auto tick=after+41000000000ULL;
 outgoing.bytes[62]=0xc5;outgoing.bytes[66]=1;tx(++tick);rx(++tick);
 outgoing.bytes[62]=0x40;
 assert(radio.knownQuicFlow(outgoing.bytes,tick,true));
 uint8_t tls[1262];memcpy(tls,outgoing.bytes,sizeof(tls));
 tls[20]=6;tls[56]=0x22;tls[57]=0x42;tls[66]=0x50;tls[67]=0x18;
 for(unsigned i=0;i<7;i++){
  tls[55]=uint8_t(1+i);radio.noteTransferPacket(tls,sizeof(tls),false,++tick);
 }
 assert(radio.knownQuicFlow(outgoing.bytes,tick,true));
 for(unsigned i=0;i<32;++i){tx(++tick);radio.noteUploadAck(outgoing,tick);}
 assert(radio.confirmedUpload(outgoing.bytes,outgoing.length,tick));
 assert(!radio.knownQuicFlow(outgoing.bytes,tick+radio.RetargetIntervalNs));
 radio.forgetPeerFlows(peer);tx(++tick);
 assert(!radio.knownQuicFlow(outgoing.bytes,tick));
}
int main(){
 reopenIdleQuic();
 {
  SharedNativeDiscovery::TransferRate rate;
  auto wide=rate;
  assert(listenerVhtTwoMax(0xfff0)==7 && listenerVhtTwoMax(0xfff5)==8);
  assert(listenerVhtTwoMax(0xfffa)==9 && listenerVhtTwoMax(0xffff)==0);
  uint8_t requested=0;
  assert(wide.wideIndex(9,9,requested)==5 && requested==4);
  auto window=[&](unsigned failures,uint32_t fallback){
   const auto sent=wide.wideMcs;
   const auto actual=sent?0x0400d010u+sent:0x104u;
   for(unsigned i=0;i<64;++i)wide.wideReceipt(sent,i<failures?fallback:actual);
  };
  window(4,0);assert(wide.wideMcs==4);
  for(unsigned mcs=5;mcs<=9;++mcs){
   window(3,0);
   assert(wide.wideIndex(9,9,requested)==9-mcs && requested==mcs);
   wide.wideReceipt(mcs-1,0);
   assert(!wide.wideSamples);
  }
  window(0,0);assert(wide.wideMcs==9);
  window(12,0x0400d018);assert(wide.wideMcs==9);
  window(13,0x0400d018);assert(wide.wideMcs==8);
  assert(wide.wideIndex(9,7,requested)==2 && requested==7);
  window(0,0);assert(wide.wideMcs==7);
  for(unsigned i=0;i<4;++i)window(13,0);
  assert(wide.wideIndex(9,7,requested)==6 && !requested);
  window(4,0);assert(!wide.wideMcs);
  window(3,0);assert(wide.wideMcs==4);
  assert(wide.wideIndex(7,9,requested)==3 && requested==4);
  assert(wide.wideIndex(7,0,requested)==4 && !requested);
  assert(wide.wideIndex(0,0,requested)==0 && !requested);
  wide.wideReceipt(0,0x104);assert(!wide.wideSamples);
  assert(rate.request(6)==5);
  for(unsigned i=0;i<64;++i)rate.sample(true);
  assert(rate.request(6)==9);
  for(unsigned i=0;i<64;++i)rate.sample(i>=12);
  assert(rate.request(6)==9);
  for(unsigned i=0;i<64;++i)rate.sample(i>=13);
  assert(rate.request(6)==5);
  for(unsigned i=0;i<64;++i)rate.sample(false);
  assert(rate.request(6)==13);
  for(unsigned i=0;i<64;++i)rate.sample(false);
  assert(rate.request(6)==13); // Lowest rate still requests ACK and can recover.
  for(unsigned i=0;i<64;++i)rate.sample(i>=4);
  assert(rate.request(6)==13);
  for(unsigned i=0;i<64;++i)rate.sample(i>=3);
  assert(rate.request(6)==5);
  rate.unsupported=true;assert(rate.request(6)==0);
  assert(rate.request(149)==9);
  assert(rate.request(149,0xff)==0x104);
  {
   auto agg=rate;agg.htReceipt(0x104,13);
   assert(!agg.htDisabled && agg.htFailure==1);
   agg.htReceipt(0x104,0x104);assert(agg.htSuccess==1);
   // C185 queue 19 reported a different PHY for one successful completion.
   agg.htReceipt(0x104,0x4001819);assert(!agg.htDisabled && agg.htSuccess==1 && agg.htFailure==2);
   while(agg.htSuccess+agg.htFailure)agg.htReceipt(0x104,0x104);
   for(unsigned i=0;i<64;++i)agg.htReceipt(0x104,i<13?0x4001819:0x104);
   assert(agg.htDisabled && agg.request(149,0xff)==9);
   for(unsigned i=0;i<64;++i)agg.sample(i>=4);
   assert(agg.htDisabled);
   for(unsigned i=0;i<64;++i)agg.sample(true);
   assert(!agg.htDisabled && listenerSisoHt(agg.request(149,0xff)));
   auto single=rate;
   single.htReceipt(0x104,13);
   single.htReceipt(0x104,0x103);
   assert(!single.htDisabled && single.htFailure==2 && !single.htUnexpected);
   for(unsigned i=2;i<64;++i)single.htReceipt(0x104,0x104);
   assert(single.request(149,0xff)==0x105);
  }
  for(unsigned m=4;m<7;++m){
   for(unsigned i=0;i<64;++i)rate.sampleHt(true);
   assert(rate.request(149,0xff)==0x101+m);
  }
  for(unsigned m=7;m>0;--m){
   for(unsigned i=0;i<64;++i)rate.sampleHt(false);
   assert(rate.request(149,0xff)==0xff+m);
  }
  for(unsigned i=0;i<64;++i)rate.sampleHt(false);
  assert(rate.request(149,0xff)==9);
  assert(rate.request(6,0x82)==0x101);
  assert(rate.request(6,0)==5);
  for(unsigned i=0;i<64;++i)rate.sampleHt(true);
  assert(rate.request(6,0x82)==0x107);
 }
 ItlP2p::SharedMacResources::Ticket t;t.serial=1;t.generation=5;t.dmaEpoch=6;t.role=6;t.mac=t.phy=t.binding=t.tsf=1;t.homePhy=0;t.separate=true;
 const uint8_t local[]={2,1,2,3,4,5};SharedNativeDiscovery n;
 {
  SharedNativeDiscovery longRun;
  const auto end=1+nativeReceiveLimit(true);
  assert(!longRun.begin(t,2,1,local,1,end+1,true));
  assert(longRun.begin(t,2,1,local,1,end,true)&&longRun.extendedScope());
  longRun.epochHostNs=1;longRun.epochGp2=0xffff0000u;
  const uint64_t sample=250000000001ULL;
  longRun.modelHostNs=sample;
  assert(longRun.dataClockCurrent(longRun.epochGp2+250000000u,sample));
  assert(!longRun.dataClockCurrent(longRun.epochGp2+250003000u,sample));
  assert(!longRun.dataClockCurrent(longRun.epochGp2+300000000u,end));
  const auto step=longRun.clockStepUs;
  longRun.roleAccepted=true;
  assert(!longRun.renewSystemClock(longRun.epochGp2+step,1+uint64_t(step)*1000));
  longRun.systemManaged=true;
  for(unsigned i=0;i<40;++i){
   const auto tick=longRun.epochHostNs+uint64_t(step+5000)*1000;
   const auto gp2=longRun.epochGp2+step+5000;
   assert(!longRun.renewSystemClock(gp2+4096,tick));
   assert(longRun.renewSystemClock(gp2,tick));
   assert(longRun.epoch==1 && longRun.epochGp2+5000==gp2 && longRun.endNs==longRun.schedule.endNs);
   assert(longRun.clockAwBase==uint16_t((i+1)*8192));
  }
  longRun.stopping=true;
  assert(!longRun.renewSystemClock(longRun.epochGp2+step,longRun.epochHostNs+uint64_t(step)*1000));
 }
 {
  SharedNativeDiscovery lateRole;
  const auto end=1+nativeReceiveLimit(true);
  assert(lateRole.begin(t,2,1,local,1,end,true));
  lateRole.systemManaged=lateRole.roleAccepted=true;
  lateRole.epochHostNs=183000000001ULL;lateRole.epochGp2=100;
  const auto now=lateRole.epochHostNs+1000000;
  assert(!lateRole.systemClockRenewalDue(now));
  lateRole.schedule.psf=lateRole.schedule.mif=1;lateRole.controlCompleted=2;
  assert(lateRole.systemClockRenewalDue(now));
  assert(!lateRole.renewSystemClock(5000,now));
  assert(lateRole.renewSystemClock(1100,now));
  assert(lateRole.endNs==lateRole.epochHostNs+nativeReceiveLimit(true));
  assert(lateRole.schedule.endNs==lateRole.endNs && lateRole.epochGp2==100 && !lateRole.clockAwBase);
  assert(!lateRole.systemClockRenewalDue(now));
 }
 assert(!n.begin(t,0,1,local,1,100));assert(!n.begin(t,2,0,local,1,100));
 assert(!n.begin(t,2,1,local,1,nativeReceiveLimit(false)+2));assert(n.begin(t,2,1,local,1,nativeReceiveLimit(false)+1));
 assert(!n.begin(t,2,2,local,1,100));assert(n.matches(2,local,5,6,2));
 assert(!n.matches(3,local,5,6,2)&&!n.matches(2,local,6,6,2)&&!n.matches(2,local,5,7,2));
 auto changed=local[5];uint8_t foreign[6];memcpy(foreign,local,6);foreign[5]=changed^2;assert(!n.matches(2,foreign,5,6,2));
 assert(!n.matches(2,local,5,6,nativeReceiveLimit(false)+1));assert(!n.confirmed());
 n.roleAccepted=true;n.schedule.psf=2;n.schedule.mif=1;n.controlCompleted=2;n.schedule.pending=true;n.schedule.inFlight=BoundedControlSchedule::Mif;
 assert(!n.confirmed());n.schedule.pending=false;assert(n.confirmed());n.controlFailed=1;assert(!n.confirmed());
 n.stopping=true;assert(!n.matches(2,local,5,6,2));
 static_assert(SharedNativeDiscovery::RecordCapacity==ItlP2p::ListenerTimeEvent::Capacity,"one native record fits every retained event");
 uint8_t wire[80]={};ItlP2p::SharedManagementTx receipt;
 for(unsigned i=0;i<300;++i){wire[0]=uint8_t(i);assert(n.recorded(wire,sizeof(wire),i,receipt));}
 assert(n.count==n.RecordCapacity&&n.recordsDropped==300-n.RecordCapacity);
 for(unsigned i=0;i<n.count;++i)assert(n.records[i].kind==300-n.RecordCapacity+i&&n.records[i].wire[0]==uint8_t(n.records[i].kind));
 assert(n.controlSequence==16); // Recording diagnostics does not assign on-air sequence numbers.
 assert(!n.recorded(wire,0,0,receipt)&&n.recordsDropped==300-n.RecordCapacity);
 std::printf("SharedNativeDiscoverySize=%zu\n",sizeof(SharedNativeDiscovery));
}
