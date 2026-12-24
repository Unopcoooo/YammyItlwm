#include <cassert>
#include <cstring>
#include <cerrno>
#include <functional>
#include "coexistence-native-abi.hpp"
#include "SharedNativeDiscovery.hpp"
#include "NativeDiscoverySession.hpp"
#include "NativeSearchOwner.hpp"
#include "SelfControlAdvertisement.hpp"
#include "fixtures/native_mif_oob.hpp"
using namespace ItlAwdl;
#ifndef EJUSTRETURN
constexpr int EJUSTRETURN=-2; // Darwin interface-filter result.
#endif
struct OSObject {};
namespace ItlAwdl {struct {OSObject *owner=nullptr;}gDataPort;}
static uint64_t nowNs=1001;
static uint64_t itlAwdlRocNowNs(){return nowNs;}
constexpr unsigned IWM_DEVICE_SYSTEM_TIME_REG=1;
constexpr int THREAD_UNINT=0,THREAD_AWAKENED=1,THREAD_TIMED_OUT=2,kMicrosecondScale=1000;
static void clock_interval_to_deadline(unsigned interval,unsigned scale,uint64_t *out){*out=nowNs+uint64_t(interval)*scale;}
struct ItlIwm {
 SharedNativeDiscovery awdlSharedNative;NativeDiscoverySession awdlNativeDiscovery;NativeSearchOwner awdlNativeSearch;
 struct {uint32_t sc_generation=5;}com;
 bool ready=true,lock=true;unsigned published=0,reads=0;
 bool awdlIbssWorkPending=false;
 struct {int control=0;}awdlListenerContextTrace;
 struct Gate {
  std::function<int()> sleep;
  int commandSleep(void *,uint64_t deadline,int){assert(deadline==nowNs+16384000 && sleep);return sleep();}
  void *wake=nullptr;bool gated=true;bool inGate(){return gated;}void commandWakeup(void *p,bool){wake=p;}}gate;
 Gate *getMainCommandGate(){return &gate;}
 Gate *getMainWorkLoop(){return &gate;}
 ItlIbssTxPort *awdlIbssTxPort=nullptr;void awdlIbssTxCancel(){assert(false);}
 bool scanning=false;
 bool awdlNativeDiscoveryReady(bool queueDuringScan=false){return ready && (!scanning || (queueDuringScan && awdlSharedNative.active && awdlNativeDiscovery.open));}
 bool awdlSharedNativeRoleReady(bool){return ready&&awdlSharedNative.confirmed();}
 bool iwm_nic_lock(void *){return lock;}void iwm_nic_unlock(void *){}
 uint32_t iwm_read_prph(void *,unsigned){++reads;return 1100;}
 void awdlNativeDiscoveryPublish(){++published;}
 bool awdlNativeDiscoveryOpen(OSObject *,uint64_t);
 void awdlSharedNativeLearnPeers();
 int awdlNativeDiscoveryOffer(OSObject *,const uint8_t *,size_t,bool mayWait=false);
 void awdlNativeDiscoveryStop();
};
#include "shared-native-learn-method.inc"
#include "shared-native-open-method.inc"
#include "shared-native-offer-method.inc"
#include "shared-native-stop-method.inc"
int main(){
 ItlIwm h;OSObject owner,foreign;gDataPort.owner=&owner;
 ItlP2p::SharedMacResources::Ticket t;t.serial=1;t.generation=5;t.dmaEpoch=6;t.role=6;t.mac=t.phy=t.binding=t.tsf=1;t.separate=true;
 auto &n=h.awdlSharedNative;assert(n.begin(t,reinterpret_cast<uintptr_t>(&owner),7,nativeMifFixtureIdentity,1000,3000001000ULL));
 h.awdlNativeSearch.epoch=7;
 assert(n.pendingService.offer(nativeMifFixture,sizeof(nativeMifFixture),n.local,invalidateOob(),7,5,1000));
 SelfControlInput input;const uint8_t peer[]={2,7,6,5,4,3};memcpy(input.source,peer,6);input.subtype=3;
 input.generation=input.currentGeneration=5;input.epochGp2=input.nowGp2=1000;input.epochHostNs=input.nowHostNs=1000;input.leaseEndNs=3000001000ULL;
 uint8_t wire[600];size_t bytes=0;SelfControlEvidence proof;
 assert(buildSelfControlAdvertisement(input,wire,sizeof(wire),bytes,proof));
 assert(n.observe(wire,bytes,1000,1000));
 n.roleAccepted=true;n.schedule.psf=n.schedule.mif=1;n.controlCompleted=2;
 auto &d=h.awdlNativeDiscovery;assert(d.begin(reinterpret_cast<uintptr_t>(&owner),7,5,n.local,1000,3000001000ULL));
 assert(!h.awdlNativeDiscoveryOpen(&foreign,7)&&!h.awdlNativeDiscoveryOpen(&owner,8));
 assert(h.awdlNativeDiscoveryOpen(&owner,7)&&d.open&&n.bsdOpened);
 assert(d.mifService.size==n.pendingService.size&&d.mifService.expires==200001000&&d.mifService.revision==n.pendingService.revision);
 const int index=d.peerIndex(peer);assert(index>=0&&d.peers[index].prepared&&!d.peers[index].published&&h.reads==1);
 assert(!h.awdlNativeDiscoveryOpen(&owner,7)&&h.published==1);
 uint8_t eth[54]={};memcpy(eth,peer,6);memcpy(eth+6,n.local,6);eth[12]=0x86;eth[13]=0xdd;
 eth[14]=0x60;eth[20]=59;eth[21]=64;assert(nativePeerIpv6FromMac(n.local,eth+22)&&nativePeerIpv6FromMac(peer,eth+38));
 assert(h.awdlNativeDiscoveryOffer(&foreign,eth,sizeof(eth))==ENETDOWN&&!h.gate.wake);
 assert(h.awdlNativeDiscoveryOffer(&owner,eth,sizeof(eth))==EOPNOTSUPP&&!h.gate.wake); // Publication must finish first.
 d.peers[index].published=true;
 assert(h.awdlNativeDiscoveryOffer(&owner,eth,sizeof(eth))==0&&d.txCount==1&&h.gate.wake==&h.awdlListenerContextTrace.control);
 h.scanning=true;assert(!h.awdlNativeDiscoveryReady());
 assert(h.awdlNativeDiscoveryOffer(&owner,eth,sizeof(eth))==0&&d.txCount==2);
 assert(h.awdlNativeDiscoveryOffer(&foreign,eth,sizeof(eth))==ENETDOWN&&d.txCount==2);
 h.scanning=false;
 {
  uint8_t bulk[1262]={};memcpy(bulk,eth,sizeof(eth));bulk[18]=bulk[58]=4;bulk[19]=bulk[59]=184;
  bulk[20]=17;bulk[54]=5;bulk[56]=7;bulk[60]=1;bulk[62]=0x40;
  n.systemManaged=true;n.transferAtNs=nowNs;memcpy(n.transferPeer,peer,6);
  auto &flow=n.transferFlows[n.transferFlowIndex];flow.at=nowNs;flow.quic=true;memcpy(flow.peer,peer,6);
  flow.ports=n.quicPorts(bulk,false);flow.uploadAckBytes=flow.bytes=n.BulkTransferBytes;
  while(d.txCount<d.MaxQueued)assert(d.offer(bulk,sizeof(bulk),nowNs));
  assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),false)==ENOBUFS && !d.creditWaits && d.nonWaitableFullOffers==1);
  NativeDiscoverySession::Packet out;
  h.gate.sleep=[&]{
   assert(d.takeTx(nowNs,out));
   assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),false)==ENOBUFS);
   assert(!d.offer(eth,sizeof(eth),nowNs)); // The final credit is reserved.
   assert(d.takeTx(nowNs,out) && d.offer(eth,sizeof(eth),nowNs));
   return THREAD_AWAKENED;
  };
  assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),true)==0 && !d.waitingPorts);
  assert(d.txCount==d.MaxQueued && d.creditAdmissions==1 && d.creditWaits==1);
  h.gate.sleep=[&]{return THREAD_TIMED_OUT;};
  const auto beforeDrop=d.completed;
  assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),true)==EJUSTRETURN && !d.waitingPorts && d.creditWaitRejects==1);
  assert(d.txCount==d.MaxQueued && d.completed==beforeDrop && d.creditAdmissions==1);
  assert(d.takeTx(nowNs,out) && h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),true)==0);
  // A 26-byte short-header datagram on the established tuple needs the same
  // admission credit as bulk data. It still uses the normal radio window.
  uint8_t small[88];memcpy(small,bulk,sizeof(small));
  small[18]=small[58]=0;small[19]=small[59]=34;
  assert(!n.confirmedUpload(small,sizeof(small),nowNs));
  ++small[55];
  assert(h.awdlNativeDiscoveryOffer(&owner,small,sizeof(small),true)==ENOBUFS && !d.shortCreditWaits);
  --small[55];
  d.waitingPorts=flow.ports;memcpy(d.waitingPeer,peer,6);
  h.gate.sleep=[&]{
   assert(d.takeTx(nowNs,out));
   return THREAD_TIMED_OUT;
  };
  assert(h.awdlNativeDiscoveryOffer(&owner,small,sizeof(small),true)==EJUSTRETURN);
  assert(d.waitingPorts==flow.ports && d.contendedCreditWaits==1 && d.shortCreditWaits==1);
  h.gate.sleep=[&]{d.waitingPorts=0;return THREAD_AWAKENED;};
  assert(h.awdlNativeDiscoveryOffer(&owner,small,sizeof(small),true)==0 && d.shortCreditWaits==2);
  assert(d.txCount==d.MaxQueued && d.contendedCreditWaits==2 && !d.waitingPorts);
  h.gate.sleep=[&]{assert(d.waitingPorts==flow.ports && d.takeTx(nowNs,out));return THREAD_AWAKENED;};
  assert(h.awdlNativeDiscoveryOffer(&owner,small,sizeof(small),true)==0 && d.shortCreditWaits==3);
  h.gate.sleep=[&]{h.ready=false;return THREAD_TIMED_OUT;};
  assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),true)==ENETDOWN && !d.waitingPorts);
  h.ready=true;
  h.gate.sleep=[&]{++d.epoch;d.waitingPorts=123;return THREAD_AWAKENED;};
  assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),true)==ENETDOWN && d.waitingPorts==123);
  --d.epoch;d.waitingPorts=0;
  // The socket can keep writing after the radio's bulk-flow classification expires.
  h.gate.sleep=[&]{flow.at=0;return THREAD_TIMED_OUT;};
  assert(h.awdlNativeDiscoveryOffer(&owner,small,sizeof(small),true)==ENOBUFS);
  assert(!d.waitingPorts && !n.confirmedUpload(small,sizeof(small),nowNs,1));
  // The next peer has replied to QUIC but the radio still credits the earlier transfer.
  auto &opening=n.transferFlows[1];opening=flow;
  opening.at=opening.quicReplyNs=nowNs;
  assert(!n.confirmedUpload(small,sizeof(small),nowNs,1));
  h.gate.sleep=[&]{assert(d.waitingPorts==opening.ports);return THREAD_TIMED_OUT;};
  assert(h.awdlNativeDiscoveryOffer(&owner,small,sizeof(small),true)==EJUSTRETURN);
  assert(d.earlyQuicCreditWaits==1 && d.earlyQuicCreditDrops==1 && !d.waitingPorts);
  ++small[55];
  assert(h.awdlNativeDiscoveryOffer(&owner,small,sizeof(small),true)==ENOBUFS);
  --small[55];
  h.gate.sleep=[&]{opening.quicReplyNs=0;return THREAD_TIMED_OUT;};
  assert(h.awdlNativeDiscoveryOffer(&owner,small,sizeof(small),true)==ENOBUFS);
  assert(d.earlyQuicCreditWaits==2 && d.earlyQuicCreditDrops==1 && !d.waitingPorts);
  opening.reset();
  auto waitsBefore=d.creditWaits;
  h.gate.sleep=[&]{assert(d.waitingPorts==flow.ports);return THREAD_TIMED_OUT;};
  assert(h.awdlNativeDiscoveryOffer(&owner,small,sizeof(small),true)==ENOBUFS);
  assert(d.creditWaits==waitsBefore+1 && !d.waitingPorts);
  assert(h.awdlNativeDiscoveryOffer(&owner,small,sizeof(small),false)==ENOBUFS && d.creditWaits==waitsBefore+1);
  ++small[55];
  assert(h.awdlNativeDiscoveryOffer(&owner,small,sizeof(small),true)==ENOBUFS && d.creditWaits==waitsBefore+1);
  auto &head=d.tx[d.txHead];const auto saved=head;
  memcpy(head.bytes,small,sizeof(small));head.length=sizeof(small);head.bytes[60]=head.bytes[61]=0;
  assert(!d.hasQueuedUdpFlow(small,sizeof(small),nowNs));
  head.bytes[61]=1;head.bytes[59]--;
  assert(!d.hasQueuedUdpFlow(small,sizeof(small),nowNs));
  head.bytes[59]++;
  assert(d.hasQueuedUdpFlow(small,sizeof(small),nowNs));
  assert(!d.hasQueuedUdpFlow(small,sizeof(small),nowNs,62+1024));
  head=saved;
  --small[55];
  h.gate.sleep=[&]{assert(d.takeTx(nowNs,out));return THREAD_AWAKENED;};
  assert(h.awdlNativeDiscoveryOffer(&owner,small,sizeof(small),true)==0 && d.txCount==d.MaxQueued);
  assert(!d.waitingPorts && !n.confirmedUpload(small,sizeof(small),nowNs,1));
  flow.at=nowNs;
  bulk[20]=6;bulk[56]=0x22;bulk[57]=0x42;bulk[66]=0x50;bulk[67]=0x18;
  flow.quic=false;flow.ports=n.quicPorts(bulk,false);
  const auto waits=d.creditWaits;
  h.gate.sleep=[] { assert(false && "Only external confirmed upload payload can wait");return THREAD_TIMED_OUT; };
  assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),false)==ENOBUFS);
  flow.uploadAckBytes=0;
  assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),true)==ENOBUFS && d.creditWaits==waits);
  flow.uploadAckBytes=n.BulkTransferBytes;
  assert(n.confirmedTcpUpload(bulk,sizeof(bulk),nowNs));
  h.gate.sleep=[] {return THREAD_TIMED_OUT;};
  assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),true)==ENOBUFS && !d.waitingPorts);
  h.gate.sleep=[&]{
   assert(d.waitingTcp && d.waitingPorts==flow.ports && d.takeTx(nowNs,out));
   assert(d.admissionLimit(bulk,sizeof(bulk))==0);
   uint8_t ack[74];memcpy(ack,bulk,sizeof(ack));ack[18]=0;ack[19]=20;ack[67]=16;
   assert(d.admissionLimit(ack,sizeof(ack))==d.ordinaryLimit()-1);
   return THREAD_AWAKENED;
  };
  assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),true)==0 && d.creditWaits==waits+2);
  assert(n.tcpCreditWaits==2 && n.tcpCreditAdmissions==1 && !d.waitingPorts && !d.waitingTcp);
  while(d.takeTx(nowNs,out)){}
  h.gate.sleep=[] {return THREAD_TIMED_OUT;};
  while(d.txCount<d.MaxQueued)assert(d.offer(bulk,sizeof(bulk),nowNs));
  for(unsigned i=0;i<d.TcpSpill;++i){
   bulk[61]=uint8_t(1+i);
   assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),true)==0 && !d.waitingPorts);
  }
  assert(d.tcpSpillAdmissions==d.TcpSpill && d.txCount==d.MaxQueued+d.TcpSpill);
  assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),true)==ENOBUFS);
  while(d.takeTx(nowNs,out)){}
  // C230 had 60 small datagrams for the previous phone ahead of the new upload.
  auto &old=d.peers[index+1];old=d.peers[index];old.key.mac[5]^=1;
  assert(nativePeerIpv6FromMac(old.key.mac,old.key.ip));
  uint8_t tail[87]={};memcpy(tail,eth,sizeof(eth));memcpy(tail,old.key.mac,6);
  memcpy(tail+38,old.key.ip,16);tail[20]=17;tail[19]=tail[59]=33;tail[54]=1;tail[56]=2;tail[60]=1;
  // C263: an unrelated peer at the tail blocked the entire TCP reserve.
  d.txHead=d.QueueCapacity-3;d.pairedTxPending=3;
  while(d.txCount<d.ordinaryLimit())assert(d.offer(bulk,sizeof(bulk),nowNs));
  assert(d.offer(tail,sizeof(tail),nowNs));
  const auto spills=d.tcpSpillAdmissions;
  for(unsigned i=1;i<d.TcpSpill;++i)assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),true)==0);
  assert(d.tcpSpillAdmissions==spills+d.TcpSpill-1 && d.txCount==d.ordinaryLimit()+d.TcpSpill);
  assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),true)==ENOBUFS);
  assert(d.offer(tail,sizeof(tail),nowNs));
  while(d.takeTx(nowNs,out)){}
  d.pairedTxPending=0;
  d.txHead=d.QueueCapacity-9;
  for(unsigned i=0;i<60;++i){tail[86]=i;assert(d.offer(tail,sizeof(tail),nowNs));}
  const auto borrowed=d.mixedAdmissions;
  for(unsigned i=0;i<d.MaxQueued;++i){
   bulk[90]=i;assert(h.awdlNativeDiscoveryOffer(&owner,bulk,sizeof(bulk),false)==0);
  }
  assert(d.mixedAdmissions==borrowed+60 && !d.offer(bulk,sizeof(bulk),nowNs));
  uint8_t id=0;
  assert(d.takeWindowTx(60,nowNs,out,id) && out.bytes[90]==0);
  assert(d.takeWindowTx(d.txCount-2,nowNs,out,id) && out.bytes[90]==126);
  assert(d.tx[(d.txHead+d.txCount-1)%d.QueueCapacity].bytes[90]==127);
  for(unsigned i=0;i<60;++i)assert(d.takeTx(nowNs,out) && out.length==87 && out.bytes[86]==i);
  assert(d.txCount==126 && d.peerLimit(bulk)==d.MaxQueued);
  while(d.takeTx(nowNs,out)){}
  // Even at the mixed limit, all in-flight packets have room to return.
  d.pairedTxPending=3;
  for(unsigned i=0;i<d.OtherPeerCapacity;++i)assert(d.offer(tail,sizeof(tail),nowNs));
  for(unsigned i=0;i<d.ordinaryLimit();++i)assert(d.offer(bulk,sizeof(bulk),nowNs));
  assert(!d.offer(bulk,sizeof(bulk),nowNs) && !d.offer(tail,sizeof(tail),nowNs));
  for(unsigned i=0;i<4;++i)assert(d.retryFront(bulk,sizeof(bulk),0,0,nowNs));
  assert(d.txCount==d.QueueCapacity && !d.retryFront(bulk,sizeof(bulk),0,0,nowNs));
  d.pairedTxPending=0;while(d.takeTx(nowNs,out)){}
  old={};
 }

 n.active=false;h.gate.wake=nullptr;
 assert(h.awdlNativeDiscoveryOffer(&owner,eth,sizeof(eth))==0&&h.gate.wake==&h.awdlIbssWorkPending);
 n.active=true;
 d.peers[index].prepared=false;nowNs=2000001001ULL;h.awdlSharedNativeLearnPeers();assert(!d.peers[index].prepared&&h.reads==1);
 h.gate.gated=false;h.gate.wake=nullptr;h.awdlNativeDiscoveryStop();assert(!d.closed&&!h.gate.wake);
 h.gate.gated=true;h.awdlNativeDiscoveryStop();assert(d.closed&&!d.open&&n.stopping&&h.gate.wake==&h.awdlListenerContextTrace.control);
}
