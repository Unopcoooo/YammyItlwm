#include <initializer_list>
#include <memory>
#include <cassert>
#include <cstdio>
#include <cstring>
#include "coexistence-native-abi.hpp"
#include "SharedNativeDiscovery.hpp"
#include "PeerMulticastWindow.hpp"
#include "NativeDiscoverySession.hpp"
#include "SharedDataRx.hpp"
#include "PeerRxBa.hpp"
using namespace ItlAwdl;
static const uint8_t local[]={2,0,0,0,0,1},remote[]={2,0,0,0,0,2};
static constexpr uint64_t start=1000000000ULL,second=start+40000000ULL;
static ItlP2p::SharedMacResources::Ticket ticket(){
 ItlP2p::SharedMacResources::Ticket t;t.serial=1;t.generation=5;t.dmaEpoch=6;t.role=6;t.separate=true;return t;
}
static size_t advertisement(uint8_t *wire,uint32_t age,const uint8_t *source=remote){
 SelfControlInput in;memcpy(in.source,source,6);in.subtype=3;in.generation=in.currentGeneration=5;
 in.epochGp2=1000;in.nowGp2=1000+age;in.epochHostNs=start;in.nowHostNs=start+uint64_t(age)*1000;
 in.leaseEndNs=start+4000000000ULL;in.selfMetric=600;
 size_t bytes=0;SelfControlEvidence proof;assert(buildSelfControlAdvertisement(in,wire,600,bytes,proof));return bytes;
}
static bool selects(const Peer &p){
 for(uint32_t age=0;age<500000;age+=1000){PeerMulticastWindow w;w.consider(p,p.syncReceivedGp2+age);if(w.peer)return true;}
 return false;
}
static void bootstrap(ItlP2p::SharedControlSession &c,unsigned samples=2){
 assert(c.open(ticket(),local,start));c.nativeIdentity=true;uint8_t wire[600];
 for(unsigned i=0;i<samples;++i){auto n=advertisement(wire,i*40000);assert(c.observe(wire,n,5,6,1200+i*40000,start+200000+uint64_t(i)*40000000));}
 assert(c.schedule.arm(5,start,c.endNs,64));
 c.count=2;c.schedule.psf=c.schedule.mif=1;c.schedule.completed=2;assert(c.close());
}
static bool shortReceive(const SharedNativeDiscovery &n,const NativeDiscoverySession &d,bool plannedData){
 (void)n;(void)plannedData;
#include "shared-native-receive-policy.inc"
 return dataReceive;
}
static ChannelEntry entry(unsigned ch){return {uint8_t(ch),nativeOperatingClass(ch)};}
struct PairReplay {
 SharedNativeDiscovery &awdlSharedNative;NativeDiscoverySession &awdlNativeDiscovery;
 PairReplay *h=this;uint64_t now=0;bool admit=true,refillMemory=true;
 unsigned doors=0,stopAt=8;
 struct {struct {PeerTxBa txBa;unsigned txBaLiveRefills=0,txBaBeyond16=0,txBaBeyond32=0,txBaRefillFrames=0,txBaRefillVisits=0,txBaRefillWindowRefusals=0;} peerLane;} awdlListenerContextTrace{};
 uint64_t itlAwdlRocNowNs(){return now;}
 struct ItlNativeTxPair;
 struct ItlSharedManagementTx {
  explicit ItlSharedManagementTx(PairReplay *r=nullptr):replay(r){}
  unsigned queueId=18;struct {unsigned residencyUid=42,maxRetireAdvance=1,error=0;} evidence;
  void *const *older=nullptr;void *held=this;unsigned olderCount=0;
  void doorbell(){++replay->doors;}
  PairReplay *replay;ItlNativeTxPair *pair=nullptr;unsigned ticket=1,targetChannel=149;bool native149=true;
  struct {size_t length=0;uint8_t storage[kAwdlDataMax]={};}buffer;
  bool startFrame(unsigned,const uint8_t*,unsigned,const uint8_t *wire,size_t size,ItlSharedManagementTx *first,unsigned retired){
   assert(retired<=olderCount+1);
   assert(first && wire==replay->awdlSharedNative.frame && size>1024);
   assert(dataLe16(wire+22)==(olderCount<<4) && dataLe16(wire+34)==olderCount); // Both sequences wrapped.
   if(olderCount+1>=PeerTxBa::FirstDoorbell)assert(replay->doors==olderCount+2-PeerTxBa::FirstDoorbell);
   if(olderCount+1>=replay->stopAt){evidence.error=133;return false;}
   return replay->admit;
  }
 };
 struct ItlNativeTxPair {
  void *buffers[PeerTxBa::MaxInFlight]={};
  unsigned retiredPrefix=0;
  bool refillClosed=false;
  ItlSharedManagementTx followers[PeerTxBa::MaxInFlight-1];
  NativeDiscoverySession::Packet firstPacket,packets[PeerTxBa::MaxInFlight-1];
  uint8_t ids[PeerTxBa::MaxInFlight-1]={};unsigned count=1,notifiedCount=0;
  explicit ItlNativeTxPair(PairReplay *r){for(auto &tx:followers)tx.replay=r;}
  bool prepareRefill(PairReplay *r,unsigned){return r->refillMemory;}
  NativeDiscoverySession::Packet &packet(unsigned i){assert(i && i<PeerTxBa::MaxInFlight);return packets[i-1];}
  ItlSharedManagementTx &member(ItlSharedManagementTx &first,unsigned i){return i?followers[i-1]:first;}
 };
#include "native-pair-submit.inc"
};
int main(){
 {
  SharedNativeDiscovery n;n.active=n.systemManaged=true;
  uint8_t packet[86]={};memcpy(packet,remote,6);memcpy(packet+6,local,6);
  packet[12]=0x86;packet[13]=0xdd;packet[14]=0x60;packet[19]=32;packet[20]=6;
  packet[54]=0x22;packet[55]=0x42;packet[56]=0xdf;packet[57]=0xb6;packet[66]=0x80;packet[67]=0x10;
  n.noteTransferPacket(packet,sizeof(packet),false,start);
  assert(n.receiveServiceAtNs==start && !n.transferRecent(start));
  packet[67]=0x04;n.noteTransferPacket(packet,sizeof(packet),false,start+1);
  packet[67]=0x10;packet[55]=0x43;n.noteTransferPacket(packet,sizeof(packet),false,start+2);
  assert(n.receiveServiceAtNs==start);
  memcpy(packet,local,6);memcpy(packet+6,remote,6);
  packet[56]=0x22;packet[57]=0x42;
  n.noteTransferPacket(packet,sizeof(packet),true,start+3);assert(n.receiveServiceAtNs==start);
  packet[66]=0x50;
  n.noteTransferPacket(packet,sizeof(packet),true,start+4);
  assert(n.receiveServiceAtNs==start+4);
  packet[56]=0xc0;packet[57]=0x2b;
  packet[66]=0x80;packet[67]=2;
  n.noteTransferPacket(packet,sizeof(packet),true,start+5,nullptr,49195);
  assert(n.receiveServiceAtNs==start+5 && !n.transferRecent(start+5));
  packet[67]=0x10; // Empty ACK.
  n.noteTransferPacket(packet,sizeof(packet),true,start+6,nullptr,49195);
  assert(n.receiveServiceAtNs==start+5);
  packet[66]=0x50;
  n.noteTransferPacket(packet,sizeof(packet),true,start+7,nullptr,49196);
  assert(n.receiveServiceAtNs==start+5);
  n.noteTransferPacket(packet,sizeof(packet),true,start+8,nullptr,49195);
  assert(n.receiveServiceAtNs==start+8 && !n.transferRecent(start+8));

 }

 {SharedNativeDiscovery::HomeBeacon h;
  h.loss(14,30,50,1,100,1,false);assert(!h.intervalTu);
  h.loss(15,30,51,1,100,2,false);assert(h.early==1 && h.waitAfterRetirement(10));
  h.loss(31,30,67,1,100,2000000000,false);assert(h.requests==1 && h.sinceNs==10);
  h.heard();h.loss(15,30,51,1,100,2000000000,false);assert(!h.intervalTu);
  h.loss(15,30,81,1,100,2000000000,false);assert(h.rearmed==1 && h.intervalTu);
  h.heard();h.loss(31,30,81,1,100,2100000000,false);assert(!h.intervalTu);
  h.loss(31,30,81,1,100,5000000000,true);assert(!h.intervalTu);
  h.loss(31,30,81,1,100,5000000000,false);assert(h.intervalTu && h.rearmed==2);
  assert(h.waitAfterRetirement(5000000000) && !h.waitAfterRetirement(5102400000));
  h.followup(6535999999,false);assert(!h.intervalTu);
  h.followup(6536000000,true);assert(!h.intervalTu);
  h.followup(6536000001,false);assert(h.intervalTu==100 && h.followups==1);
  h.heard();h.followup(9000000000,false);assert(!h.intervalTu);
  assert(!h.retryProbe(5,5) && !h.retryProbe(4,5) && h.retryProbe(3,5));
  assert(!h.retryProbe(3,5) && !h.retryProbe(2,5) && !h.retryProbe(1,5));
  assert(!h.retryProbe(0,5) && !h.retryProbe(5,5) && h.retryProbe(2,5));
  assert(h.probeRetries==2);
 }
 {SharedNativeDiscovery::HomeBeacon burst;
  burst.loss(249,30,4,0,100,100,false);burst.heard();
  burst.repeatProbe(600000000,100);assert(burst.confirmRecovery && burst.followups==1);
  assert(burst.waitAfterRetirement(600000001));burst.repeatProbe(700000000,100);
  assert(burst.waitAfterRetirement(804800000) && !burst.waitAfterRetirement(804800001));
  burst.repeatProbe(900000000,100);burst.followup(1600000000,false);
  assert(!burst.intervalTu && !burst.confirmRecovery && burst.requests==2);
  burst.loss(240,30,6,0,100,2000000000,false);burst.heard();
  burst.repeatProbe(2600000000,100);burst.heard();assert(!burst.confirmRecovery && burst.beacons==3);
 }
 {SharedNativeDiscovery::HomeBeacon recovery;
  recovery.loss(31,30,0,0,0,1,false);assert(!recovery.waitAfterRetirement(1));
  recovery.loss(31,30,0,0,100,2,false);assert(recovery.waitAfterRetirement(1000));
  recovery.loss(31,30,0,0,100,3,false);assert(recovery.waitAfterRetirement(102400999));
  assert(!recovery.waitAfterRetirement(102401000) && recovery.timeouts==1);
  recovery.loss(31,30,0,0,100,102401001,false);assert(!recovery.intervalTu);
  recovery.loss(31,30,0,0,100,2000000000,false);recovery.heard();
  assert(!recovery.waitAfterRetirement(2000000001) && recovery.requests==2 && recovery.beacons==1);
  recovery={};recovery.loss(31,30,0,0,65535,1,false);assert(recovery.waitAfterRetirement(300000000));
  assert(!recovery.waitAfterRetirement(300000000+uint64_t(NativeSyncProfile::periodUs)*kChannelSequenceSlots*1000));
 }
 {SharedNativeDiscovery n;auto session=std::make_unique<NativeDiscoverySession>();auto &d=*session;d.open=true;
  d.peerPublished=true;d.peerSubmitted=100;assert(!shortReceive(n,d,false));
  d.txCount=1;n.requestWindow.delayUs=n.NoVisit;assert(!shortReceive(n,d,true));
  n.requestWindow.delayUs=0;assert(shortReceive(n,d,true));
  n.requestWindow.delayUs=5000;assert(shortReceive(n,d,true));
  n.requestWindow.delayUs=n.NoVisit;assert(shortReceive(n,d,false));
  n.ticket.homePhy=0;d.txCount=0;assert(shortReceive(n,d,false));
  d.peerSubmitted=0;assert(!shortReceive(n,d,false));
  d.txCount=1;assert(shortReceive(n,d,true));
  d.open=false;assert(!shortReceive(n,d,false));
 }

 ItlP2p::SharedControlSession c;bootstrap(c);auto &p=c.peerModel.peers[0];
 assert(c.peerModel.count==1&&c.peerNextId==1&&p.diagnosticId==1&&p.timing.streak>=2&&p.timing.consistent&&selects(p));
 {auto baseline=p;baseline.diagnosticId=0;assert(!selects(baseline));}
 {
  auto session=std::make_unique<NativeDiscoverySession>();auto &d=*session;
  assert(d.begin(1,9,5,local,start,start+nativeReceiveLimit(false)));
  d.open=true;
  assert(d.peerCapacity()==8);
  d.sharedBsd=true;
  assert(d.peerCapacity()==16);
  PeerTable model{};
  const uint32_t gp2=kPeerTimeoutUs+100;
  for(unsigned i=0;i<d.PeerCapacity;++i){
   auto &entry=model.peers[i];
   entry=p;entry.address[5]=uint8_t(i+2);entry.lastSeenGp2=gp2;
   ++model.count;
   assert(d.learnPeer(entry,5,9,gp2,6,&model));
   d.peers[i].prepared=d.peers[i].published=true;
  }
  auto newPeer=p;newPeer.address[5]=uint8_t(d.PeerCapacity+2);newPeer.lastSeenGp2=gp2;
  d.sharedBsd=false;
  assert(d.peerIndex(model.peers[8].address)<0 && !d.learnPeer(newPeer,5,9,gp2,6));
  d.sharedBsd=true;
  assert(d.peerIndex(model.peers[15].address)==15);
  assert(!d.learnPeer(newPeer,5,9,gp2,6,&model));
  for(const auto &entry:d.peers)assert(entry.published && !entry.retiring);
  model.peers[0].lastSeenGp2=gp2-kPeerTimeoutUs-1;
  d.sharedUnicastObserved(model.peers[0].address,8,start);
  assert(!d.peers[0].lastUnicastNs);
  d.sharedUnicastObserved(model.peers[0].address,9,start);
  const auto evidenceEnd=start+d.TransferFlowLifetimeNs;
  assert(!d.learnPeer(newPeer,5,9,gp2,6,&model,evidenceEnd-1));
  assert(d.peers[0].published && !d.peers[0].retiring);
  assert(!d.learnPeer(newPeer,5,9,gp2,6,&model,evidenceEnd,d.peers[0].key.mac));
  assert(d.peers[0].published && !d.peers[0].retiring);
  memcpy(d.tx[0].bytes,d.peers[0].key.mac,6);d.tx[0].at=evidenceEnd;d.txCount=1;
  assert(!d.learnPeer(newPeer,5,9,gp2,6,&model,evidenceEnd));
  assert(d.peers[0].published && !d.peers[0].retiring);
  d.txCount=0;
  // Under capacity pressure prefer the stale peer with no unicast history.
  model.peers[1].lastSeenGp2=model.peers[0].lastSeenGp2;
  assert(!d.learnPeer(newPeer,5,9,gp2,6,&model,evidenceEnd));
  assert(d.peers[1].retiring && d.peers[0].published);
  d.completeSharedPeerRetirement(1);
  model.peers[1].lastSeenGp2=gp2;
  assert(d.learnPeer(model.peers[1],5,9,gp2,6,&model,evidenceEnd));
  d.peers[1].prepared=d.peers[1].published=true;
  assert(!d.learnPeer(newPeer,5,9,gp2,6,&model,evidenceEnd));
  assert(d.peers[0].retiring && !d.peers[0].published && d.peers[0].key.valid());
  assert(!d.learnPeer(newPeer,5,9,gp2,6,&model));
  model.peers[0].lastSeenGp2=gp2;
  assert(!d.learnPeer(model.peers[0],5,9,gp2,6,&model));
  d.seen[0].valid=true;
  memcpy(d.seen[0].mac,model.peers[0].address,6);
  d.completeSharedPeerRetirement(0);
  assert(!d.seen[0].valid && !d.peers[0].key.valid());
  assert(d.learnPeer(newPeer,5,9,gp2,6,&model));
  assert(d.peerIndex(newPeer.address)==0 && !d.peers[0].published);
 }
 auto mainSession=std::make_unique<SharedNativeDiscovery>();
 auto &n=*mainSession;assert(n.begin(ticket(),1,9,local,second+1000000,second+1000000+nativeReceiveLimit(false)));
 assert(n.importBootstrap(c,second+1000000)&&n.bootstrapSeeded&&n.nextPeerId==1);
 assert(!memcmp(&n.peers,&c.peerModel,sizeof(n.peers))&&n.modelHostNs==c.peerLastNs&&!n.roleAccepted&&!n.confirmed());
 assert(!n.importBootstrap(c,second+1000000)&&selects(n.peers.peers[0]));
 {
  const auto now=n.startNs;
  auto &peer=n.peers.peers[0];
  const auto gp2=peer.syncReceivedGp2;
  const auto oldChannels=peer.channels;
  for(unsigned i=0;i<16;++i)peer.channels.entries[i]=entry(i<11?149:6);
  auto session=std::make_unique<NativeDiscoverySession>();auto &d=*session;
  assert(d.begin(1,n.epoch,5,local,now,n.endNs));
  d.open=d.sharedBsd=true;
  assert(d.learnPeer(peer,5,n.modelEpoch,gp2,6));
  d.peers[0].prepared=d.peers[0].published=true;
  n.systemManaged=true;
  assert(!d.txCount && n.selectPeerChannel(d,gp2,now)==149);
  assert(n.selectPeerChannel(d,gp2+kPeerTimeoutUs+1,now)==6);
  d.peers[0].published=false;
  assert(n.selectPeerChannel(d,gp2,now)==6);
  d.peers[0].published=true;
  peer.timing.consistent=false;
  assert(n.selectPeerChannel(d,gp2,now)==6);
  peer.timing.consistent=true;
  for(unsigned i=0;i<11;++i)peer.channels.entries[i]=entry(44);
  assert(n.selectPeerChannel(d,gp2,now)==44);
  for(unsigned i=0;i<16;++i)peer.channels.entries[i]=entry(i<6?157:i<8?149:i==8?6:0);
  NativeChannelMask permitted;permitted.set(149,true);
  assert(n.selectPeerChannel(d,gp2,now,peer.address,false,&permitted)==149);
  permitted.set(157,true);
  assert(n.selectPeerChannel(d,gp2,now,peer.address,false,&permitted)==157);
  for(unsigned i=0;i<6;++i)peer.channels.entries[i].auxiliary=131;
  assert(n.selectPeerChannel(d,gp2,now,peer.address,false,&permitted)==149);
  const uint8_t phonePrimary[]={165,165,149,0,0,0,0,165,6,165,149,165,0,0,0,165};
  for(unsigned i=0;i<16;++i)peer.channels.entries[i]=entry(phonePrimary[i]);
  permitted.set(165,true);
  assert(n.selectPeerChannel(d,gp2,now,peer.address,false,&permitted)==165);
  {
   auto txStorage=std::make_unique<SharedNativeDiscovery>(n);auto &tx=*txStorage;
   memcpy(tx.transferPeer,peer.address,6);tx.transferAtNs=now;tx.radioChannel=149;
   auto &flow=tx.transferFlows[tx.transferFlowIndex];
   memcpy(flow.peer,peer.address,6);flow.at=now;flow.quic=true;
   flow.uploadAckBytes=flow.bytes=tx.BulkTransferBytes;flow.wideFeedback.earlyUpload=true;
   auto &check=flow.comparison;const auto span=check.Span;
   assert(tx.wideTransferChannel(d,gp2,now,permitted)==149);
   check.advance(149,now,200000);check.advance(149,now+span,4000);
   assert(check.homeSample && check.homeBytes==200000);
   tx.modelHostNs=now+span; // A fresh advertisement at each comparison.
   assert(tx.wideTransferChannel(d,gp2,now+span,permitted)==165);
   {
    auto homeStorage=std::make_unique<SharedNativeDiscovery>(tx);auto &home=*homeStorage;
    home.preferWideDiscovery=home.wide80=true;
    auto &f=home.transferFlows[home.transferFlowIndex];const auto at=now+span;
    f.downloadFeedback.observeFeedback(true,home.BulkTransferBytes,at);
    for(unsigned i=0;i<3;++i)f.downloadFeedback.observeFeedback(false,32,at);
    assert(home.wideTransferChannel(d,gp2,at,permitted)==165);
    f.downloadFeedback.observeFeedback(false,32,at);
    assert(home.wideTransferChannel(d,gp2,at,permitted)==149);
    auto alternateOnly=permitted;alternateOnly.set(149,false);
    assert(home.wideTransferChannel(d,gp2,at,alternateOnly)==165);
    auto clients=std::make_unique<NativeDiscoverySession>(d);
    clients->txCount=2;
    f.ports=0x12342242;
    for(unsigned i=0;i<2;++i){
     auto &packet=clients->tx[i];
     packet.at=at-f.downloadFeedback.CycleNs;packet.length=1100;
     auto *eth=packet.bytes;memcpy(eth,peer.address,6);
     eth[12]=0x86;eth[13]=0xdd;eth[14]=0x60;eth[18]=4;eth[19]=22;
     eth[20]=17;eth[54]=0x12;eth[55]=0x34;eth[56]=0x22;eth[57]=0x42;
     eth[58]=4;eth[59]=22;eth[60]=1;eth[62]=0x40;
    }
    assert(home.wideTransferChannel(*clients,gp2,at,permitted)==165);
    {
     auto shared=home;
     auto waiting=std::make_unique<NativeDiscoverySession>(*clients);
     auto &phone=shared.peers.peers[0];
     for(auto &slot:phone.channels.entries)if(slot.channel==165)slot=entry(157);
     auto &other=shared.peers.peers[shared.peers.count++];other=phone;other.address[5]^=2;
     for(auto &slot:other.channels.entries)slot=entry(149);
     assert(waiting->learnPeer(other,5,shared.modelEpoch,gp2,149));
     auto &neighbor=waiting->peers[waiting->peerIndex(other.address)];
     neighbor.prepared=neighbor.published=true;shared.advertisedSlots=0xffff;
     auto &upload=shared.transferFlows[shared.transferFlowIndex];auto &q=upload.comparison;
     const auto returned=at+5741741000ULL, decision=returned+span;
     shared.endNs=decision+2*span;shared.modelHostNs=upload.at=shared.transferAtNs=decision;
     // C216: fresh, progressing file traffic never needs to leave a single MPDU queued for a whole cycle.
     {
      auto state=std::make_unique<SharedNativeDiscovery>(shared);auto &initial=*state;
      auto test=std::make_unique<NativeDiscoverySession>(*waiting);
      auto &file=initial.transferFlows[initial.transferFlowIndex];auto &price=file.comparison;
      const uint8_t channels[]={149,149,149,149,157,157,157,157,6,149,149,149,157,157,157,157};
      for(unsigned i=0;i<16;++i)initial.peers.peers[0].channels.entries[i]=entry(channels[i]);
      file.quic=false;file.ports=0x12342242;
      file.at=initial.transferAtNs=initial.modelHostNs=decision;
      file.homeUploadAckNs=file.homeUploadReturnNs=decision;
      price={};price.start=decision;price.homeBytes=377314;price.homeSample=true;
      test->txCount=32;
      for(unsigned i=0;i<test->txCount;++i){
       auto &p=test->tx[i];p=test->tx[0];p.at=decision-291000000;p.length=1500;
       auto *eth=p.bytes;eth[18]=5;eth[19]=166;eth[20]=6;eth[66]=0x50;eth[67]=0x18;
      }
      auto chooseInitial=[&](uint64_t t){return initial.wideTransferChannel(*test,gp2,t,permitted);};
      assert(!initial.queuedUploadPair(*test,decision,true) && initial.queuedUploadPair(*test,decision,true,true));
      assert(chooseInitial(decision)==157 && price.firstUploadProbe && price.firstDecision==price.ProbeSelected);
      test->txCount=2;assert(chooseInitial(decision)==149 && !price.firstUploadProbe && price.firstDecision==price.NeedBacklog);
      file.homeUploadReturnNs=0;test->txCount=0;
      assert(!file.homeCarriesTransfer(decision) && chooseInitial(decision)==149 && !price.firstUploadProbe);
      file.homeUploadReturnNs=decision;
      test->txCount=32;initial.receiveServiceAtNs=decision-1000;
      assert(chooseInitial(decision)==149 && price.firstDecision==price.ServiceBusy);initial.receiveServiceAtNs=0;
      test->tx[0].at=decision-1000000;assert(chooseInitial(decision)==149);test->tx[0].at=decision-291000000;
      auto &contender=test->peers[test->peerIndex(other.address)];contender.synRetried=true;contender.synAt=decision;
      assert(chooseInitial(decision)==149 && !price.firstUploadProbe);
      contender.synAt=decision-SharedNativeDiscovery::UploadFeedback::CycleNs;
      assert(test->otherPeerAwaitingSynAck(initial.transferPeer,decision));
      assert(chooseInitial(decision)==157 && price.firstUploadProbe);
      contender.synRetried=false;
      file.wideRxBytes=initial.BulkTransferBytes;assert(chooseInitial(decision)==149);file.wideRxBytes=0;
      for(auto &e:initial.peers.peers[0].channels.entries)if(e.channel==157)e=entry(165);
      assert(chooseInitial(decision)==165 && price.firstUploadProbe);
      initial.scheduleDiscoveryReturn(*test,165,gp2,decision);
      assert(initial.discoveryReturnNs==decision+span);
      file.moved(149,165,decision,decision,true);initial.radioChannel=165;
      initial.measureUploadCompletion(file,decision+span-1000000,1200000);
      initial.modelHostNs=decision+span-1;
      assert(chooseInitial(decision+span-1)==165);
      contender.synRetried=true;contender.synAt=decision+span-1;
      assert(chooseInitial(decision+span-1)==149);contender.synRetried=false;
      assert(chooseInitial(decision+span)==165); // A fast first visit keeps its grant until discovery needs it.
      initial.receiveServiceAtNs=decision+span;
      assert(chooseInitial(decision+span)==149);
      initial.receiveServiceAtNs=0;
      file.moved(165,149,decision+span,decision+span,false);initial.radioChannel=149;
      price.advance(149,decision+span+1000000,1400);
      assert(price.roundTripUs && price.trialChannel==165);
      // C217: the same phone changed its 165 slots to 161 after the measured round trip.
      const auto recovered=decision+2*span+1000000;
      file.at=initial.transferAtNs=initial.modelHostNs=recovered;
      initial.endNs=recovered+4*span;
      file.homeUploadAckNs=file.homeUploadReturnNs=recovered;
      price.advance(149,recovered-1000000,581131);price.advance(149,recovered,1400);
      permitted.set(161,true);
      for(auto &e:initial.peers.peers[0].channels.entries)if(e.channel==165)e=entry(161);
      file.quic=true;
      for(unsigned i=0;i<test->txCount;++i){test->tx[i]=clients->tx[0];test->tx[i].at=recovered-291000000;}
      assert(initial.otherDiscoveryPeer(*test,gp2,recovered));
      contender.synRetried=true;contender.synAt=recovered;
      assert(chooseInitial(recovered)==149);contender.synRetried=false;
      assert(chooseInitial(recovered)==161 && price.firstUploadProbe);
      file.moved(149,161,recovered,recovered,true);initial.radioChannel=161;
      price.advance(161,recovered+span-1000000,22000);
      file.moved(161,149,recovered+span,recovered+span,false);initial.radioChannel=149;
      price.advance(149,recovered+span+1000000,580000);
      const auto next=recovered+2*span+1000000;
      file.at=initial.transferAtNs=initial.modelHostNs=next;
      file.homeUploadAckNs=file.homeUploadReturnNs=next;price.advance(149,next,1400);
      for(unsigned i=0;i<test->txCount;++i)test->tx[i].at=next-file.wideFeedback.CycleNs;
      assert(chooseInitial(next)==149 && price.slower.has(161));
      for(auto &e:initial.peers.peers[0].channels.entries)if(e.channel==161)e=entry(165);
      assert(chooseInitial(next)==165 && !price.firstUploadProbe);
      price.homeBytes=1500000;assert(chooseInitial(next)==149);
      initial.peers.count=1;
      assert(!initial.otherDiscoveryPeer(*test,gp2,next));
      assert(chooseInitial(next)==149); // A sampled slower channel must also yield without a third peer.
      permitted.set(161,false);
      price.reset();
      for(const auto bytes:price.sampledBytes)assert(!bytes);
      assert(!price.slower.has(161) && !price.roundTrip && file.quic && file.ports);
      price.sampledBytes[165]=131450;file.reset();
      assert(!file.at && !file.quic && !file.ports && !file.uploadAckBytes && !price.sampledBytes[165]);
     }
     // C215: the 157 round trip, including both retunes, beat a still-working 149.
     upload.moved(149,157,at,at,true);q.advance(157,returned-1000000,785882);
     upload.moved(157,149,returned,returned,false);
     q.advance(149,returned,139104);q.advance(149,decision,4000);
     assert(q.trialBytes==287040 && q.homeBytes==139104);
     upload.homeUploadAckNs=upload.homeUploadReturnNs=decision;
     for(unsigned i=0;i<2;++i)waiting->tx[i].at=decision-upload.wideFeedback.CycleNs;
     auto choose=[&]{return shared.wideTransferChannel(*waiting,gp2,decision,permitted);};
     assert(shared.otherDiscoveryPeer(*waiting,gp2,decision) && shared.queuedUploadPair(*waiting,decision,true));
     assert(choose()==157 && !shared.heldUploadForDiscovery);
     neighbor.synRetried=true;neighbor.synAt=decision;assert(choose()==149 && shared.heldUploadForDiscovery);neighbor.synRetried=false;
     q.homeBytes=323692;assert(choose()==149);q.homeBytes=139104;
     q.bytes=q.trialBytes;assert(choose()==149);q.bytes=4000;
     q.slower.set(157,true);assert(choose()==149 && !shared.heldUploadForDiscovery);q.slower.set(157,false);
     waiting->txCount=1;assert(choose()==149);waiting->txCount=2;
     upload.wideRxBytes=shared.BulkTransferBytes;assert(choose()==149 && !shared.heldUploadForDiscovery);
     upload.wideRxBytes=0;
     q.finish(q.trialBytes,decision); // An uncharged trial supersedes the earlier round-trip sample.
     assert(!q.roundTripUs && choose()==149 && shared.heldUploadForDiscovery);
    }
    clients->txCount=4;clients->tx[3]=clients->tx[2]=clients->tx[0];
    clients->tx[0].bytes[55]^=1;clients->tx[2].softwareRetries=1;
    assert(!home.queuedUploadPair(*clients,at) && home.wideTransferChannel(*clients,gp2,at,permitted)==165);
    ++clients->tx[1].at;assert(home.wideTransferChannel(*clients,gp2,at,permitted)==149);
    --clients->tx[1].at;clients->tx[0]=clients->tx[1];clients->txCount=2;
    for(unsigned i=0;i<16;++i)home.peers.peers[0].channels.entries[i]=entry(i<2?157:i<4?149:6);
    assert(home.wideTransferChannel(*clients,gp2,at,permitted)==149);
    for(auto &slot:home.peers.peers[0].channels.entries)slot=entry(6);
    auto onlySix=permitted;onlySix.set(6,true);
    assert(home.wideTransferChannel(*clients,gp2,at,onlySix)==6);
    home.peers.peers[0]=peer;
    ++clients->tx[0].at;
    assert(home.wideTransferChannel(*clients,gp2,at,permitted)==149);
    --clients->tx[0].at;
    f.wideRxBytes=home.BulkTransferBytes;
    assert(home.wideTransferChannel(*clients,gp2,at,permitted)==149);
    f.wideRxBytes=0;clients->tx[1].bytes[55]^=1;
    assert(home.wideTransferChannel(*clients,gp2,at,permitted)==149);
    const auto cycle=f.downloadFeedback.CycleNs;
    assert(f.homeCarriesTransfer(at+cycle) && !f.homeCarriesTransfer(at+2*cycle));
   }
   {
    auto multi=tx;auto clientsCopy=std::make_unique<NativeDiscoverySession>(d);auto &clients=*clientsCopy;
    multi.preferWideDiscovery=multi.wide80=true;
    multi.scheduleDiscoveryReturn(clients,165,gp2,now+span);
    assert(!multi.discoveryReturnNs); // A lone upload keeps the winning alternate.
    auto &other=multi.peers.peers[multi.peers.count++];other=peer;
    other.address[5]^=2;
    for(auto &slot:other.channels.entries)slot=entry(149);
    assert(clients.learnPeer(other,5,multi.modelEpoch,gp2,149));
    const auto otherIndex=clients.peerIndex(other.address);assert(otherIndex>=0);
    clients.peers[otherIndex].prepared=clients.peers[otherIndex].published=true;
    multi.advertisedSlots=0;
    multi.scheduleDiscoveryReturn(clients,165,gp2,now+span);assert(!multi.discoveryReturnNs);
    multi.advertisedSlots=0xffff;
    {
     // C213: each 157 visit and its mandatory return rebuilt the station and BA.
     // Replay a fresh home completion on each comparison, with a second peer needing 149.
     auto shared=multi;
     auto &phone=shared.peers.peers[0];
     for(auto &slot:phone.channels.entries)if(slot.channel==165)slot=entry(157);
     auto &upload=shared.transferFlows[shared.transferFlowIndex];
     auto at=now+span;
     shared.endNs=at+16*span;
     for(unsigned i=0;i<13;++i,at+=span){
      shared.transferAtNs=upload.at=shared.modelHostNs=at;
      upload.comparison.advance(149,at,25832);
      assert(shared.wideTransferChannel(clients,gp2,at,permitted)==149);
     }
     // A measured stall can use the advertised alternate even with the rendezvous obligation.
     shared.transferAtNs=upload.at=shared.modelHostNs=at+span;
     upload.comparison.advance(149,at,1200); // One stray completion does not qualify as a working bulk route.
     assert(shared.wideTransferChannel(clients,gp2,at+span,permitted)==157);
     upload.comparison.homeSample=false;
     upload.comparison.slower.set(157,true);
     for(auto &slot:phone.channels.entries)if(slot.channel==149)slot=entry(0);
     assert(shared.wideTransferChannel(clients,gp2,at+span,permitted)==157);
     // An incompatible operating class is also unusable for sampling the home channel.
     phone.channels.entries[2]={149,131};
     assert(shared.wideTransferChannel(clients,gp2,at+span,permitted)==157);
    }
    {
     // File bytes ACKed on 157 in five C214 excursions. A discovery deadline
     // arrived in each burst, and the final return never completed a home file frame.
     // The last value counts ACK bytes in captured TX windows between control frames on 157.
     const unsigned acked[]={413784,540785,343068,397869,179846};
     const auto at=now+span;
     for(const auto bytes:acked){
      auto replay=multi;
      auto waiting=std::make_unique<NativeDiscoverySession>(clients);
      auto &f=replay.transferFlows[replay.transferFlowIndex];
      replay.endNs=at+NativeDiscoverySession::TransferFlowLifetimeNs+2*span;
      for(auto &slot:replay.peers.peers[0].channels.entries)if(slot.channel==165)slot=entry(157);
      f.comparison.homeBytes=82593;
      replay.scheduleDiscoveryReturn(*waiting,157,gp2,at);
      assert(replay.discoveryReturnNs==at+span);
      replay.radioChannel=157;replay.radioRetunedNs=at;f.moved(149,157,at,at,true);
      replay.measureUploadCompletion(f,at+span-1000000,bytes);
      auto choose=[&](uint64_t when){
       replay.transferAtNs=f.at=replay.modelHostNs=when;
       return replay.wideTransferChannel(*waiting,gp2,when,permitted);
      };
      assert(choose(at+span)==157);
      // C245 returned during a productive excursion, before its discovery deadline.
      auto &sequence=replay.peers.peers[0].channels;
      const auto original=sequence;
      for(unsigned i=0;i<sequence.count;++i)sequence.entries[i]=entry(i<3?157:149);
      const auto active=at+span-500000;
      assert(choose(active)==157 && replay.retuneChecks.keptProductive==1);
      assert(replay.selectPeerChannel(*waiting,gp2,active,replay.transferPeer,false,&permitted,0)==149);
      for(unsigned i=0;i<sequence.count;++i)sequence.entries[i]=entry(149);
      assert(choose(active)==149);
      assert(replay.retuneChecks.returnReason==decltype(replay.retuneChecks)::ReturnReason::ScheduleChanged);
      sequence=original;
      // A live request for a different peer can claim the discovery return immediately.
      auto &other=waiting->peers[otherIndex];other.synRetried=true;other.synAt=at+span;
      assert(choose(at+span)==149);other.synRetried=false;
      // Reply to another peer's incoming TCP open even when it sits behind file packets.
      waiting->txCount=2;
      auto &synAck=waiting->tx[(waiting->txHead+1)%waiting->QueueCapacity];
      synAck.length=74;synAck.at=at+span;memcpy(synAck.bytes,other.key.mac,6);
      auto *eth=synAck.bytes;eth[12]=0x86;eth[13]=0xdd;eth[14]=0x60;eth[18]=0;eth[19]=20;eth[20]=6;
      eth[54]=0x22;eth[55]=0x42;eth[56]=0xc0;eth[57]=1;eth[66]=0x50;eth[67]=0x12;
      assert(choose(at+span)==149);
      eth[67]=0x10;assert(choose(at+span)==157); // Plain ACKs are not negotiation.
      eth[67]=0x12;synAck.at=at+span-waiting->QueuedLifetimeNs-1;
      assert(choose(at+span)==157);
      waiting->txCount=0;
      // A stopped burst also gives discovery its turn. Continuously busy traffic still has a bound.
      auto &background=replay.transferFlows[(replay.transferFlowIndex+1)%4];
      background=f; // Another tuple on the same peer must not keep this physical visit alive.
      replay.measureUploadCompletion(background,at+span+f.wideFeedback.CycleNs-1,bytes);
      assert(choose(at+span+f.wideFeedback.CycleNs)==149);
      const auto maximum=at+NativeDiscoverySession::TransferFlowLifetimeNs;
      replay.measureUploadCompletion(f,maximum-1000000,bytes);
      assert(choose(maximum)==149);
      replay.scheduleDiscoveryReturn(*waiting,149,gp2,maximum);replay.radioChannel=149;
      replay.radioRetunedNs=maximum;replay.alternateUploadAckNs=0;
      f.moved(157,149,maximum,maximum,false);
      assert(choose(maximum+span-1)==149);
      assert(choose(maximum+span)==157); // No first returning ACK to close the comparison.
      auto &price=f.comparison;
      assert(price.roundTrip && price.homeSample && !price.homeBytes);
      const auto late=maximum+2*span;
      const auto expected=uint32_t(uint64_t(price.bytes)*span/(late-price.start));
      price.advance(149,late,1400);
      assert(!price.roundTrip && price.sampledBytes[157]==expected && expected>=replay.BulkTransferBytes);
      price.advance(149,late+span,1400);
      f.moved(149,157,late+span,late+span,true);
      assert(price.roundTrip && price.sampledBytes[157]==expected);
     }
    }
    auto download=multi;
    auto &rx=download.transferFlows[download.transferFlowIndex];
    rx.uploadAckBytes=0;rx.wideRxBytes=download.BulkTransferBytes-1;
    download.scheduleDiscoveryReturn(clients,165,gp2,now+span);assert(!download.discoveryReturnNs);
    ++rx.wideRxBytes;
    download.scheduleDiscoveryReturn(clients,165,gp2,now+span);
    assert(download.discoveryReturnNs==now+2*span);
    download.radioChannel=165;download.modelHostNs=now+2*span-1;
    assert(download.wideTransferChannel(clients,gp2,now+2*span-1,permitted)==165);
    assert(download.wideTransferChannel(clients,gp2,now+2*span,permitted)==149);
    multi.scheduleDiscoveryReturn(clients,165,gp2,now+span);
    const auto due=multi.discoveryReturnNs;assert(due==now+2*span);
    multi.radioChannel=165;
    multi.scheduleDiscoveryReturn(clients,157,gp2,due-1);assert(multi.discoveryReturnNs==due);
    --multi.peers.count; // The saved home visit survives loss of the other peer's advertisements.
    multi.modelHostNs=due-1;
    assert(multi.wideTransferChannel(clients,gp2,due-1,permitted)==165);
    assert(multi.wideTransferChannel(clients,gp2,due,permitted)==149);
    multi.scheduleDiscoveryReturn(clients,149,gp2,due);assert(!multi.discoveryReturnNs);
    multi.radioChannel=149;
    assert(multi.wideTransferChannel(clients,gp2,due,permitted)==165); // The other peer has left.
    multi.scheduleDiscoveryReturn(clients,165,gp2,due);
    assert(multi.discoveryReturnNs==due+span); // A single missed advertisement on the home visit cannot strand the peer.
    multi.radioChannel=165;multi.scheduleDiscoveryReturn(clients,149,gp2,due+span);
    multi.radioChannel=149;multi.transferAtNs=multi.transferFlows[multi.transferFlowIndex].at=multi.modelHostNs=due+span;
    assert(multi.wideTransferChannel(clients,gp2,due+span,permitted)==165);
    multi.scheduleDiscoveryReturn(clients,165,gp2,due+span);
    assert(!multi.discoveryReturnNs); // No peer in the refreshed home map across two visits.

   }
   {
    auto measured=tx;
    measured.preferWideDiscovery=measured.wide80=true;
    auto &phone=measured.peers.peers[0];
    auto &upload=measured.transferFlows[measured.transferFlowIndex];
    SharedFollowerWindow clock;
    assert(clock.resolvePeer(phone,gp2,165));
    const auto period=NativeSyncProfile::periodUs;
    measured.epochGp2=measured.advertisedAwZeroGp2=clock.boundary-(clock.aw/NativeSyncProfile::presence)*period;
    measured.clockAwBase=0;measured.advertisedSlots=0x0404;
    bool trial=false;
    assert(measured.admitPeerMove(165,1,gp2,now+span,trial) && trial);
    auto tcp=measured;tcp.transferFlows[tcp.transferFlowIndex].quic=false;
    {
     auto receive=std::make_unique<SharedNativeDiscovery>(tcp);
     auto &f=receive->transferFlows[receive->transferFlowIndex];
     f.tcpInbound=true;f.ports=(54764u<<16)|8770;f.bytes=f.wideRxBytes=receive->BulkTransferBytes;
     f.uploadAckBytes=0;f.rxAmpdu=0;f.bulkRxChannel=149;f.at=f.lastBulkRxNs=now+span;
     assert(!receive->admitPeerMove(165,0xffff,gp2,now+span,trial,false,false,true,false));
     assert(receive->admitPeerMove(165,0xffff,gp2,now+span,trial,false,false,true,true));
     f.lastBulkRxNs=0;
     assert(receive->admitPeerMove(165,0xffff,gp2,now+span,trial,false,false,true,false));
    }
    assert(tcp.admitPeerMove(165,1,gp2,now+span,trial) && trial);
    assert(measured.retuneChecks.homeOverlapUs==2*period && measured.retuneChecks.candidateOverlapUs==period);
    // More nominal slots on a narrower primary do not buy more usable airtime.
    assert(!measured.admitPeerMove(165,1,gp2,now+span,trial,false,false,false,false) && !trial);
    assert(measured.admitPeerMove(165,0xffff,gp2,now+span,trial,false,false,false,false) && !trial);
    assert(!measured.admitPeerMove(165,0x0404,gp2,now+span,trial) && !trial);
    {
     auto sparse=std::make_unique<SharedNativeDiscovery>(measured);
     auto &price=sparse->transferFlows[sparse->transferFlowIndex].comparison;
     price.firstUploadProbe=true;
     assert(sparse->admitPeerMove(165,3,gp2,now+span,trial,false,false,false,false) && trial);
     assert(!sparse->admitPeerMove(165,3,gp2,now+span,trial,false,true,false,false));
     assert(!sparse->admitPeerMove(165,3,gp2,now+span,trial,false,false,true,false));
     price.sampledBytes[165]=1;
     assert(!sparse->admitPeerMove(165,3,gp2,now+span,trial,false,false,false,false));
    }
    {
     auto history=std::make_unique<SharedNativeDiscovery>(measured);
     auto &f=history->transferFlows[history->transferFlowIndex];
     f.comparison.homeSample=true;f.comparison.homeBytes=100000;
     f.comparison.departureHomeBytes=400000;f.comparison.trialChannel=165;
     f.comparison.sampledBytes[165]=250000;f.homeUploadAckNs=now+span;
     assert(!history->admitPeerMove(165,0xffff,gp2,now+span,trial,false,false,false,false));
     assert(history->admitPeerMove(165,0xffff,gp2,now+span,trial,false,false,false,true));
     f.homeUploadAckNs=0;
     assert(history->admitPeerMove(165,0xffff,gp2,now+span,trial,false,false,false,false));
    }
    {
     // C227 phone offered seven home and eight alternate slots. A round trip
     // would remove the current BA twice for one extra slot per sequence.
     auto copy=std::make_unique<SharedNativeDiscovery>(measured);
     auto &active=*copy;
     auto &f=active.transferFlows[active.transferFlowIndex];
     f.homeUploadAckNs=f.homeUploadReturnNs=now+span;
     f.comparison.homeBytes=1314579;f.comparison.homeSample=true;
     active.advertisedSlots=0xffff;
     auto &slots=active.peers.peers[0].channels.entries;
     for(unsigned i=0;i<16;++i)slots[i]=entry(i<7?149:i<15?161:6);
     assert(!active.admitPeerMove(161,0xffff,gp2,now+span,trial,true));
     assert(active.retuneChecks.keptUploadBa==1);
     assert(active.admitPeerMove(161,0xffff,gp2,now+span,trial,false));
     f.homeUploadAckNs=f.homeUploadReturnNs=0;
     assert(active.admitPeerMove(161,0xffff,gp2,now+span,trial,true));
     f.homeUploadAckNs=f.homeUploadReturnNs=now+span;
     slots[6]=entry(161);
     assert(active.admitPeerMove(161,0xffff,gp2,now+span,trial,true));
     assert(!active.admitPeerMove(161,0xffff,gp2,now+span,trial,true,true));
     f.comparison.sampledBytes[161]=f.comparison.homeBytes+1;
     assert(active.admitPeerMove(161,0xffff,gp2,now+span,trial,true,true));
     f.homeUploadAckNs=f.homeUploadReturnNs=0;
     assert(active.admitPeerMove(161,0xffff,gp2,now+span,trial,false,true));
     assert(!active.admitPeerMove(161,0xffff,gp2,now+span,trial,false,true,true));
     active.advertisedSlots=0xffff;
     f.quic=true;f.homeUploadAckNs=now;active.radioRetunedNs=now;
     assert(!active.admitPeerMove(161,0xffff,gp2,now+span,trial));
     f.homeUploadAckNs=now+span;
     assert(!active.admitPeerMove(161,0xffff,gp2,now+2*span,trial,true));
     assert(active.admitPeerMove(161,0xffff,gp2,now+3*span,trial));
     active.advertisedSlots=0;
     assert(active.admitPeerMove(161,0xffff,gp2,now+span,trial));
     active.advertisedSlots=0xffff;
     f.uploadAckBytes=0;f.wideRxBytes=active.BulkTransferBytes;
     f.bulkRxChannel=149;f.rxAmpdu=2498;f.lastBulkRxNs=now;
     const auto moveAt=now+2771425274ULL; // C236 last sampled home RX to completed move.
     assert(!active.admitPeerMove(161,0xffff,gp2,moveAt,trial,false,true));
     assert(!active.admitPeerMove(161,0xffff,gp2,moveAt,trial));
     assert(active.admitPeerMove(161,0xffff,gp2,now+2*span,trial,false,true));
     active.advertisedSlots=0;
     assert(active.admitPeerMove(161,0xffff,gp2,moveAt,trial,false,true));
     f.wideRxBytes=0;f.uploadAckBytes=active.BulkTransferBytes;
     assert(active.admitPeerMove(161,0xffff,gp2,now+span,trial,false,true,true));
    }
    upload.comparison.homeBytes=0;
    assert(!measured.admitPeerMove(165,1,gp2,now+span,trial));
    assert(measured.admitPeerMove(165,0xffff,gp2,now+span,trial) && !trial);
    upload.comparison.homeBytes=200000;
    upload.wideRxBytes=measured.BulkTransferBytes;
    assert(!measured.admitPeerMove(165,1,gp2,now+span,trial));
    const auto homeZero=measured.advertisedAwZeroGp2;
    // Two home slots lose 427 us each to phase offset; two alternate slots add no full RX visit.
    measured.advertisedAwZeroGp2=homeZero+427;
    assert(!measured.admitPeerMove(165,3,gp2,now+span,trial));
    assert(measured.retuneChecks.homeOverlapUs==2*(period-427) && measured.retuneChecks.candidateOverlapUs==2*period);
    assert(measured.admitPeerMove(165,0xffff,gp2,now+span,trial) && !trial);
    measured.advertisedAwZeroGp2=homeZero;
    upload.wideRxBytes=0;upload.comparison.slower.set(165,true);
    assert(!measured.admitPeerMove(165,1,gp2,now+span,trial));
    for(auto &slot:phone.channels.entries)if(slot.channel==165)slot=entry(153);
    assert(measured.admitPeerMove(153,1,gp2,now+span,trial) && trial);
    phone.channels.encoding=3;phone.channels.entries[0].auxiliary=131;
    assert(!measured.admitPeerMove(153,1,gp2,now+span,trial));
    phone.timing.consistent=false;
    assert(!measured.admitPeerMove(153,0xffff,gp2,now+span,trial) && measured.retuneChecks.peerTimingMissing==1);
   }
   {
    auto round=check;
    const auto departure=now+span;
    round.moved(149,157,departure+span/4,departure);
    round.advance(157,departure+span/2,250000);
    round.advance(157,departure+span*5/4,0);
    round.moved(157,149,departure+span*3/2);
    round.advance(149,departure+span*7/4,0);
    assert(round.roundTrip && !round.homeSample && !round.trialBytes);
    round.advance(149,departure+2*span,1400);
    assert(!round.roundTrip && round.roundTripBytes==250000 && round.roundTripUs==2*span/1000);
    assert(round.trialBytes==125000 && round.slower.has(157) && !round.homeSample && round.bytes==1400);
    // A silent return may authorize recovery, but a later home ACK must restore the comparison baseline.
    auto quiet=check;quiet.moved(149,165,departure,departure);
    quiet.advance(165,departure+span/2,250000);
    quiet.moved(165,149,departure+span);
    quiet.checkUploadReturn(departure+2*span,departure+span);
    assert(quiet.roundTrip && quiet.homeSample && !quiet.homeBytes);
    quiet.advance(149,departure+3*span,1400);
    assert(quiet.slower.has(165) && !quiet.homeSample && quiet.homeBytes==check.homeBytes);
    quiet.advance(149,departure+4*span,0);
    assert(quiet.homeSample && quiet.homeBytes==1400);
    auto win=check;win.moved(149,165,departure,departure);
    win.advance(165,departure+span/2,500000);win.moved(165,149,departure+span);
    win.advance(149,departure+2*span,1400);
    assert(!win.slower.has(165) && win.trialBytes==250000);
    SharedNativeDiscovery::TransferFlow upload={};
    upload.comparison=check;upload.quic=true;upload.uploadAckBytes=SharedNativeDiscovery::BulkTransferBytes;
    upload.moved(149,153,departure+span/2,departure,true);
    upload.comparison.advance(153,departure+span,250000);
    upload.moved(153,149,departure+span*3/2,departure+span,false);
    upload.comparison.advance(149,departure+2*span,0);
    assert(upload.comparison.roundTrip && !upload.comparison.homeSample);
    upload.comparison.advance(149,departure+2*span,1400);
    assert(upload.comparison.slower.has(153) && upload.comparison.trialBytes==125000);
    upload.comparison=check;upload.moved(149,157,departure+span/2,departure,false);
    assert(!upload.comparison.roundTrip && upload.comparison.measuring);
    upload.quic=false;upload.comparison=check;
    upload.moved(149,157,departure+span/2,departure,true);
    assert(upload.comparison.roundTrip && upload.comparison.start==departure);
    auto abandoned=check;abandoned.moved(149,157,departure,departure);
    abandoned.moved(157,6,departure+span);assert(!abandoned.roundTrip && !abandoned.trialBytes);
   }
   check.moved(149,165,now+span);tx.radioChannel=165;
   check.advance(165,now+span,100000);auto faster=check;
   faster.advance(165,now+span+1,120000);faster.advance(165,now+2*span,0);
   assert(!faster.measuring && !faster.slowerChannel && faster.trialBytes==220000);
   faster.backlogged(149,now+2*span);assert(!faster.measuring);
   faster.backlogged(165,now+2*span);assert(faster.measuring);
   faster.advance(165,now+2*span+1,80000);
   faster.backlogged(165,now+2*span+2); // Repeated pressure must not reset the measurement.
   faster.advance(165,now+3*span,0);
   assert(faster.slower.has(165) && faster.trialBytes==80000);
   tx.modelHostNs=now+2*span;
   assert(tx.wideTransferChannel(d,gp2,now+2*span,permitted)==149);
   assert(check.slowerChannel==165 && check.slower.has(165) && check.trialBytes==100000);
   auto secondCandidate=check;
   secondCandidate.moved(165,149,now+2*span);
   secondCandidate.advance(149,now+2*span,220000);secondCandidate.advance(149,now+3*span,0);
   secondCandidate.moved(149,157,now+3*span);
   secondCandidate.advance(157,now+4*span,0);
   assert(secondCandidate.slower.has(165) && secondCandidate.slower.has(157));
   permitted.set(149,false);
   assert(tx.wideTransferChannel(d,gp2,now+2*span,permitted)==165);
   permitted.set(149,true);check.moved(165,149,now+2*span);tx.radioChannel=149;
   check.advance(149,now+2*span,200000);check.advance(149,now+3*span,0);
   tx.modelHostNs=now+3*span;
   assert(tx.wideTransferChannel(d,gp2,now+3*span,permitted)==149);
   // A slow first trial cannot exclude the channel for the lifetime of a busy upload.
   const auto retry=now+2*span+NativeDiscoverySession::TransferFlowLifetimeNs;
   for(auto t=now+3*span;t<retry;t+=span)check.advance(149,t,180000);
   check.advance(149,retry,0);
   assert(check.slower.has(165)); // Home still outperforms the alternative.
   check.advance(149,retry+span,90000);check.advance(149,retry+2*span,0);
   assert(!check.slower.has(165) && !check.slowerChannel && check.homeSample);
   tx.transferAtNs=flow.at=tx.modelHostNs=retry+2*span;
   assert(tx.wideTransferChannel(d,gp2,retry+2*span,permitted)==165);
   const auto saved=n.radioChannel;
   memcpy(n.transferPeer,peer.address,6);n.transferAtNs=now;n.radioChannel=165;
   assert(n.wideTransferChannel(d,gp2,now,permitted)==165);
   peer.timing.consistent=false;
   assert(n.wideTransferChannel(d,gp2+500000,now+500000000,permitted)==165);
   assert(n.wideTransferChannel(d,gp2+kPeerTimeoutUs,now+uint64_t(kPeerTimeoutUs)*1000,permitted)==149);
   permitted.set(165,false);
   assert(n.wideTransferChannel(d,gp2,now,permitted)==149);
   peer.timing.consistent=true;permitted.set(165,true);
   for(auto &slot:peer.channels.entries)if(slot.channel==165)slot=entry(149);
   assert(n.wideTransferChannel(d,gp2,now,permitted)==149);
   n.radioChannel=saved;n.transferAtNs=n.alternateLastScheduleNs=0;memset(n.transferPeer,0,6);
  }
  const uint8_t macPrimary[]={149,149,149,149,149,149,157,157,6,6,149,6,6,6,157,157};
  for(unsigned i=0;i<16;++i)peer.channels.entries[i]={macPrimary[i],uint8_t(macPrimary[i]==6?81:128)};
  assert(n.selectPeerChannel(d,gp2,now,peer.address,false,&permitted)==149);
  permitted.set(149,false);
  assert(n.selectPeerChannel(d,gp2,now,peer.address,false,&permitted)==6);
  permitted.set(6,true);
  assert(n.selectPeerChannel(d,gp2,now,peer.address,false,&permitted,149)==6);
  assert(n.selectPeerChannel(d,gp2+kPeerTimeoutUs+1,now,peer.address,false,&permitted,149)==149);
  for(auto &slot:peer.channels.entries)if(slot.channel==149)slot={157,128};
  assert(n.selectPeerChannel(d,gp2,now,peer.address,false,&permitted)==157);
  assert(!peerPrimaryCompatible(155,128) && !peerPrimaryCompatible(157,131));
  for(unsigned i=0;i<16;++i)peer.channels.entries[i]=entry(i<11?44:6);
  auto &other=n.peers.peers[1];
  other=peer;other.address[5]=3;other.diagnosticId=2;
  for(unsigned i=0;i<11;++i)other.channels.entries[i]=entry(149);
  n.peers.count=2;
  assert(d.learnPeer(other,5,n.modelEpoch,gp2,6));
  d.peers[1].prepared=d.peers[1].published=true;
  assert(n.selectPeerChannel(d,gp2,now)==6);
  assert(n.selectTransferChannel(d,gp2,now)==6);
  uint8_t packet[14+40+20+1024]={};
  memcpy(packet,other.address,6);memcpy(packet+6,local,6);
  packet[12]=0x86;packet[13]=0xdd;packet[14]=0x60;
  packet[18]=4;packet[19]=20;packet[20]=6;packet[66]=0x50;
  packet[54]=0x80;packet[55]=1;packet[56]=0x80;packet[57]=2;
  n.noteTransferPacket(packet,sizeof(packet),false,now);
  assert(n.selectTransferChannel(d,gp2,now)==6);
  packet[56]=0x22;packet[57]=0x42;
  packet[18]=0;packet[19]=20;
  n.noteTransferPacket(packet,74,false,now);
  assert(n.selectTransferChannel(d,gp2,now)==6);
  packet[18]=4;packet[19]=20;
  auto sendSegments=[&](bool receive,uint32_t seq,unsigned count){
   for(unsigned i=0;i<count;++i,seq+=1024){
    for(unsigned j=0;j<4;++j)packet[58+j]=uint8_t(seq>>(24-j*8));
    n.noteTransferPacket(packet,sizeof(packet),receive,now);
    n.noteTransferPacket(packet,sizeof(packet),receive,now); // Retransmissions do not count twice.
   }
  };
  sendSegments(false,0xfffff000u,8);
  assert(n.selectTransferChannel(d,gp2,now)==6); // Full-sized discovery segments alone do not retune.
  sendSegments(false,0x1000,8);
  assert(n.selectTransferChannel(d,gp2,now)==149); // Upload to the remote listener.
  assert(n.retuneTransferChannel(d,gp2,now)==6); // A pipelined upload alone cannot move the radio.
  {
   auto tx=n;
   const auto index=tx.transferFlowIndex;
   const auto ports=tx.transferFlows[index].ports;
   for(unsigned i=0;i<8;++i){
    ++packet[55];tx.noteTransferPacket(packet,sizeof(packet),false,now+i+1);
   }
   packet[55]-=8;
   assert(tx.transferFlows[index].ports==ports && tx.transferFlows[index].bytes>=tx.BulkTransferBytes);
   NativeDiscoverySession::Packet bulk={};bulk.length=sizeof(packet);
   memcpy(bulk.bytes,packet,sizeof(packet));bulk.bytes[67]=0x18;
   assert(tx.tcpTransferTx(bulk,now) && tx.bulkTxPacket(bulk,now));
   auto fragment=bulk;fragment.length=122;fragment.bytes[18]=0;fragment.bytes[19]=68;
   assert(!tx.aggregateTxPacket(fragment,now));
   assert(!tx.uploadWindowPacket(bulk,now));
   assert(!tx.confirmedTcpUpload(bulk.bytes,bulk.length,now));
   auto sequence=[&](uint32_t value){for(unsigned i=0;i<4;++i)bulk.bytes[58+i]=uint8_t(value>>(24-8*i));};
   auto ordered=std::make_unique<SharedNativeDiscovery>(tx);
   for(unsigned i=0;i<4;++i){sequence(0xfffffc00u+i*1024);ordered->noteUploadAck(bulk,now);}
   assert(ordered->transferFlows[index].uploadAckBytes==4096);
   sequence(0xfffffc00u);
   tx.noteUploadAck(bulk,now);
   tx.noteUploadAck(bulk,now+1);
   assert(tx.uploadServiceAtNs==now);
   assert(!tx.uploadWindowPacket(bulk,now) && tx.transferFlows[tx.transferFlowIndex].uploadAckBytes==1024);
   sequence(0xfffffe00u);tx.noteUploadAck(bulk,now);
   assert(tx.transferFlows[tx.transferFlowIndex].uploadAckBytes==1536);
   for(unsigned i=0;i<15;++i){sequence(512+i*1024);tx.noteUploadAck(bulk,now);}
   assert(tx.confirmedTcpUpload(bulk.bytes,bulk.length,now));
   assert(!tx.bulkTxPacket(fragment,now) && tx.aggregateTxPacket(fragment,now));
   fragment.bytes[67]=0x10;assert(tx.aggregateTxPacket(fragment,now));
   fragment.softwareRetries=1;assert(!tx.aggregateTxPacket(fragment,now));fragment.softwareRetries=0;
   ++fragment.bytes[55];assert(!tx.aggregateTxPacket(fragment,now));--fragment.bytes[55];
   fragment.bytes[67]=0x11;assert(!tx.aggregateTxPacket(fragment,now));fragment.bytes[67]=0x10;
   fragment.length=74;fragment.bytes[19]=20;assert(!tx.aggregateTxPacket(fragment,now));
   ++bulk.bytes[55];assert(!tx.confirmedTcpUpload(bulk.bytes,bulk.length,now));--bulk.bytes[55];
   bulk.bytes[67]=0x11;assert(!tx.confirmedTcpUpload(bulk.bytes,bulk.length,now));bulk.bytes[67]=0x18;
   {
    auto home=tx;home.radioChannel=149;home.wide80=home.preferWideDiscovery=true;
    auto &flow=home.transferFlows[home.transferFlowIndex];
    for(unsigned i=0;i<20;++i){
     sequence(0x10000+i*1024);home.noteTransferPacket(bulk.bytes,bulk.length,false,now);home.noteUploadAck(bulk,now);
    }
    assert(!flow.homeCarriesTransfer(now) && flow.homeUploadAckNs==now);
    uint8_t ack[74];memcpy(ack,bulk.bytes,sizeof(ack));memcpy(ack,local,6);memcpy(ack+6,other.address,6);
    memcpy(ack+54,bulk.bytes+56,2);memcpy(ack+56,bulk.bytes+54,2);
    ack[18]=0;ack[19]=20;ack[67]=0x10;
    for(unsigned j=0;j<4;++j)ack[62+j]=uint8_t(flow.tail>>(24-8*j));
    ++ack[55];home.noteTransferPacket(ack,sizeof(ack),true,now);--ack[55];
    assert(!flow.homeCarriesTransfer(now) && !home.reply.acked);
    home.noteTransferPacket(ack,sizeof(ack),true,now);
    assert(home.reply.acked==now && home.reply.channel==149 && home.reply.tail==flow.tail);
    auto wait=home.reply;
    wait.observe(ack,true,1,now+1,149);assert(!wait.current(now+1));
    wait=home.reply;ack[67]=0x14;wait.observe(ack,true,0,now+1,149);assert(!wait.current(now+1));ack[67]=0x10;
    assert(flow.homeCarriesTransfer(now));
    home.noteTransferPacket(ack,sizeof(ack),true,now+1);assert(flow.homeUploadReturnNs==now);
    assert(!flow.homeCarriesTransfer(now+flow.comparison.Span));
    auto finalPart=bulk;finalPart.length=122;finalPart.bytes[18]=0;finalPart.bytes[19]=68;
    const auto before=flow.tail;const auto priorBytes=flow.bytes;
    for(unsigned j=0;j<4;++j)finalPart.bytes[58+j]=uint8_t(before>>(24-8*j));
    home.noteTransferPacket(finalPart.bytes,finalPart.length,false,now+2);
    assert(flow.tail==before+48 && flow.bytes==priorBytes && flow.at==now+2);
    for(unsigned j=0;j<4;++j)ack[62+j]=uint8_t(flow.tail>>(24-8*j));
    home.noteTransferPacket(ack,sizeof(ack),true,now+3);
    assert(flow.peerTcpAck==flow.tail && flow.homeUploadReturnNs==now+3);
    ++ack[65];home.noteTransferPacket(ack,sizeof(ack),true,now+4);
    assert(flow.homeUploadReturnNs==now+3);
    assert(flow.txFeedbackNs==now);
    auto piggy=finalPart;memcpy(piggy.bytes,ack,sizeof(ack));
    piggy.bytes[19]=68;piggy.bytes[67]=0x18;
    flow.peerTcpAck=before;flow.homeUploadReturnNs=now;
    home.noteTransferPacket(piggy.bytes,piggy.length,true,now+5);
    assert(flow.peerTcpAck==before && !home.tcpPayloadProgress);
    --piggy.bytes[65];
    home.noteTransferPacket(piggy.bytes,piggy.length,true,now+6);
    assert(flow.peerTcpAck==before+48 && flow.homeUploadReturnNs==now+6 && home.tcpPayloadProgress==1);
    flow.moved(149,165,now,0,false);assert(!flow.homeCarriesTransfer(now) && !flow.txFeedbackNs);
   }
   auto queue=new NativeDiscoverySession{};queue->open=true;queue->endNs=now+1000;
   bulk.at=now;queue->txHead=queue->QueueCapacity-1;queue->tx[queue->txHead]=queue->tx[0]=bulk;
   queue->txCount=1;assert(!tx.queuedUploadPair(*queue,now));
   queue->txCount=2;assert(tx.queuedUploadPair(*queue,now));
   ++queue->tx[0].bytes[55];assert(!tx.queuedUploadPair(*queue,now));
   queue->txCount=4;queue->tx[1]=queue->tx[2]=bulk;
   assert(tx.queuedUploadPair(*queue,now,false,false,2));
   assert(!tx.queuedUploadPair(*queue,now,false,false,1) && !tx.queuedUploadPair(*queue,now,false,false,3));
   delete queue;
   assert(tx.uploadWindowPacket(bulk,now));
   auto tail=bulk;tail.length=75;tail.bytes[18]=0;tail.bytes[19]=21;
   assert(tx.uploadWindowPacket(tail,now) && tx.shortBulkUnicast(tail,now) && !tx.bulkTxPacket(tail,now));
   ++tail.bytes[55];assert(!tx.uploadWindowPacket(tail,now) && !tx.shortBulkUnicast(tail,now));
   ++bulk.bytes[55];assert(!tx.bulkTxPacket(bulk,now));--bulk.bytes[55];
   bulk.softwareRetries=1;assert(tx.uploadWindowPacket(bulk,now) && !tx.bulkTxPacket(bulk,now));
   bulk.windowRetry=true;assert(tx.uploadWindowPacket(bulk,now) && tx.bulkTxPacket(bulk,now));
   bulk.softwareRetries=2;assert(tx.uploadWindowPacket(bulk,now) && !tx.bulkTxPacket(bulk,now));
   bulk.softwareRetries=0;bulk.windowRetry=false;
   PeerTxBa ba;ba.window=64;assert(ba.supplyLimit()==64);
   auto shortBatch=ba;
   shortBatch.finishSupply(6,1,false);
   assert(shortBatch.supplyLimit()==28 && shortBatch.postingLimit(0)==28);
   shortBatch.finishSupply(6,1,false);
   assert(shortBatch.supplyLimit()==24);
   shortBatch.finishSupply(6,6,false);assert(shortBatch.supplyLimit()==4);
   auto rolling=ba;rolling.finishSupply(40,4,false,24);assert(rolling.supplyLimit()==32);
   rolling.finishSupply(32,0,true,16);assert(rolling.supplyLimit()==36);
   ba.finishSupply(16,6,false);assert(ba.supplyLimit()==10);
   assert(ba.postingLimit(0)==10 && ba.postingLimit(6)==16 && ba.postingLimit(60)==64);
   assert(!ba.shortRefillAllowed(8) && ba.shortRefillAllowed(7));
   auto limited=ba;limited.window=12;assert(limited.postingLimit(6)==12);
   limited.finishSupply(12,0,true,6);assert(limited.supplyLimit()==12);
   ba.finishSupply(10,10,false);assert(ba.supplyLimit()==4);
   ba.finishSupply(3,0,true);ba.finishSupply(4,0,false);assert(ba.supplyLimit()==4);
   ba.finishSupply(4,0,true);assert(ba.supplyLimit()==5);
   ba.window=3;assert(ba.supplyLimit()==3);
   assert(!tx.tcpTransferTx(bulk,now+tx.RetargetIntervalNs));
  }
  {
   const auto at=now+2*SharedNativeDiscovery::UploadFeedback::CycleNs;
   auto handoff=std::make_unique<SharedNativeDiscovery>(n);
   assert(handoff->transferRecent(at) && !handoff->bulkWindowPeer(other.address,at));
   NativeDiscoverySession::Packet oldUpload={};oldUpload.length=sizeof(packet);
   memcpy(oldUpload.bytes,packet,sizeof(packet));
   uint8_t incoming[sizeof(packet)];memcpy(incoming,packet,sizeof(packet));
   memcpy(incoming,local,6);memcpy(incoming+6,peer.address,6);
   incoming[56]=0x22;incoming[57]=0x42;
   const auto publication=d.peers[0];
   d.peers[0].incomingSynAt=at-1;
   d.peers[0].incomingPort=dataBe16(incoming+54)+1;
   RawRxMetadata metadata;
   auto sendIncoming=[&](uint64_t tick){
    for(unsigned i=1;i<=17;++i){
     incoming[58]=incoming[59]=incoming[61]=0;incoming[60]=uint8_t(i*4);
     handoff->noteTransferPacket(incoming,sizeof(incoming),true,tick,&metadata,0,&d);
    }
   };
   sendIncoming(at);
   assert(!memcmp(handoff->transferPeer,other.address,6));
   d.peers[0].incomingPort=dataBe16(incoming+54);
   handoff->transferAtNs=at-1;
   sendIncoming(at);
   assert(!memcmp(handoff->transferPeer,other.address,6));
   handoff->transferAtNs=now;
   assert(!d.txCount);
   oldUpload.at=at;d.tx[d.txHead]=oldUpload;d.txCount=1;
   sendIncoming(at);
   assert(!memcmp(handoff->transferPeer,other.address,6));
   auto &oldAck=d.tx[d.txHead];
   ++oldAck.bytes[55]; // Discovery to the old peer uses another TCP tuple.
   assert(handoff->transferPeerQueued(d,at) && !handoff->transferPeerQueued(d,at,true));
   --oldAck.bytes[55];
   oldAck.length=74;oldAck.bytes[18]=0;oldAck.bytes[19]=20;
   oldAck.bytes[66]=0x50;oldAck.bytes[67]=0x10;
   assert(handoff->transferPeerQueued(d,at));
   sendIncoming(at);
   assert(!memcmp(handoff->transferPeer,peer.address,6));
   assert(handoff->transferFlows[handoff->transferFlowIndex].tcpInbound);
   assert(d.txCount==1 && oldAck.bytes[67]==0x10);
   d.txCount=0;d.peers[0]=publication;
  }
  n.transferAtNs=0;
  packet[54]=0x22;packet[55]=0x42;packet[56]=0x80;packet[57]=1;
  sendSegments(false,0,16);
  assert(n.selectTransferChannel(d,gp2,now)==149);
  assert(n.selectTransferChannel(d,gp2+kPeerTimeoutUs+1,now)==6);
  assert(!n.transferRecent(now+SharedNativeDiscovery::RetargetIntervalNs));
  {
   auto inbound=n;
   inbound.transferAtNs=0;
   for(auto &flow:inbound.transferFlows)flow={};
   memcpy(packet,local,6);memcpy(packet+6,other.address,6);
   for(unsigned i=0;i<16;++i){
    packet[60]=uint8_t(i*4);packet[61]=0;
    inbound.noteTransferPacket(packet,sizeof(packet),true,now);
   }
   assert(inbound.bulkWindowPeer(other.address,now));
   {
    auto rx=inbound;rx.wide80=rx.preferWideDiscovery=true;rx.radioChannel=149;
    RawRxMetadata rate={};rate.rateValid=rate.ampdu=true;rate.rateFlags=(1u<<26)|(2u<<11)|(1u<<4);
    packet[60]=64;rx.noteTransferPacket(packet,sizeof(packet),true,now,&rate);
    const auto &flow=rx.transferFlows[rx.transferFlowIndex];
    assert(flow.rxVht80Two==1 && flow.rxAmpdu==1 && flow.lastBulkRxNs==now && flow.bulkRxChannel==149);
    rx.noteTransferPacket(packet,sizeof(packet),true,now,&rate);
    assert(flow.rxAmpdu==1 && flow.wideRxBytes==1024);
    packet[60]=60;
   }
   {
    NativeDiscoverySession::Packet ack={};ack.length=74;
    memcpy(ack.bytes,packet,74);memcpy(ack.bytes,other.address,6);memcpy(ack.bytes+6,local,6);
    memcpy(ack.bytes+54,packet+56,2);memcpy(ack.bytes+56,packet+54,2);
    ack.bytes[18]=0;ack.bytes[19]=20;ack.bytes[67]=0x10;
    assert(inbound.receiveFeedback(ack,now) && inbound.tcpTransferTx(ack,now));
    assert(!inbound.bulkTxPacket(ack,now));
    {
     auto rx=inbound;rx.wide80=rx.preferWideDiscovery=true;rx.radioChannel=149;
     auto &flow=rx.transferFlows[rx.transferFlowIndex];
     for(unsigned i=16;i<32;++i){
      packet[60]=uint8_t(i*4);rx.noteTransferPacket(packet,sizeof(packet),true,now);
     }
     packet[60]=60;
     auto receipt=[&](uint32_t seq){for(unsigned i=0;i<4;++i)ack.bytes[62+i]=uint8_t(seq>>(24-8*i));rx.noteUploadAck(ack,now);};
     const auto end=flow.tail;
     ++ack.bytes[55];receipt(end);--ack.bytes[55];
     for(unsigned i=0;i<4;++i)receipt(end-100);
     receipt(end+1);receipt(end-101);
     assert(!flow.homeCarriesTransfer(now) && flow.downloadFeedback.cycleRxPackets==1);
     receipt(end-50);receipt(end-1);receipt(end);
     assert(flow.homeCarriesTransfer(now) && !flow.homeCarriesTransfer(now+2*flow.downloadFeedback.CycleNs));
     auto later=now+flow.downloadFeedback.CycleNs; // A gap fill needs a fresh return visit without adding throughput.
     rx.noteTransferPacket(packet,sizeof(packet),true,later);
     assert(rx.receiveFeedback(ack,later) && flow.tail==end);
    }
    ++ack.bytes[55];assert(!inbound.receiveFeedback(ack,now));--ack.bytes[55];
    ack.bytes[67]=2;assert(!inbound.tcpTransferTx(ack,now));
   }
   inbound.radioChannel=149;
   const auto recovery=now+SharedNativeDiscovery::TransferChannelTrial::CycleNs;
   const auto sampled=inbound.transferChannelTrial.bytes6;
   packet[60]=0; // An earlier segment repeated after the narrow bulk window expired.
   inbound.noteTransferPacket(packet,sizeof(packet),true,recovery);
   assert(inbound.bulkWindowPeer(other.address,recovery) && inbound.alternateLastRxNs==recovery);
   packet[18]=0;packet[19]=21; // A one-byte gap fill also keeps the return path active.
   inbound.noteTransferPacket(packet,75,true,recovery+1);
   assert(inbound.transferAtNs==recovery+1 && inbound.transferChannelTrial.bytes6==sampled);
   ++packet[57];
   inbound.noteTransferPacket(packet,75,true,recovery+2);
   assert(inbound.transferAtNs==recovery+1);
   --packet[57];packet[19]=20;inbound.noteTransferPacket(packet,74,true,recovery+3);
   assert(inbound.transferAtNs==recovery+1);
   packet[18]=4;
   inbound.noteTransferPacket(packet,sizeof(packet),true,recovery+1+SharedNativeDiscovery::RetargetIntervalNs);
   assert(inbound.transferAtNs==recovery+1);
  }
  // Replay the wire header of the iPhone's C125o Initial, then the same UDP flow.
  n.transferAtNs=0;
  uint8_t udp[14+40+8+1200]={};
  memcpy(udp,local,6);memcpy(udp+6,other.address,6);
  udp[12]=0x86;udp[13]=0xdd;udp[14]=0x60;udp[18]=4;udp[19]=0xb8;udp[20]=17;
  udp[22]=udp[38]=0xfe;
  const uint8_t initial[]={0xf0,0xdb,0xe7,0x2f,4,0xb8,0x2d,0x42,0xc5,0,0,0,1,8,
    0x0e,0xfc,0x86,8,0x7c,0x3e,0xa3,0xa9,4,0x4f,0xf9,0x89,0x3b};
  memcpy(udp+54,initial,sizeof(initial));
  {
   auto h=std::make_unique<SharedNativeDiscovery>(n);
   auto &old=h->transferFlows[0];auto &next=h->transferFlows[1];
   old={};next={};h->transferFlowIndex=0;h->transferAtNs=now;h->receiveServiceAtNs=now;
   memcpy(h->transferPeer,peer.address,6);memcpy(old.peer,peer.address,6);
   old.tcpInbound=true;old.ports=0x12342242;old.at=now;
   const auto tick=now+3*SharedNativeDiscovery::UploadFeedback::CycleNs;
   NativeDiscoverySession::Packet p={};p.length=sizeof(udp);memcpy(p.bytes,udp,sizeof(udp));
   memcpy(p.bytes,other.address,6);memcpy(p.bytes+6,local,6);p.bytes[62]=0x40;
   next.quic=next.quicLocalSeen=true;next.at=tick;next.ports=h->quicPorts(p.bytes,false);
   memcpy(next.peer,other.address,6);
   auto session=std::make_unique<NativeDiscoverySession>(d);
   session->open=session->sharedBsd=true;session->closed=false;session->epoch=h->epoch;session->generation=h->ticket.generation;
   auto burst=[&](unsigned count){for(unsigned i=0;i<count;++i)h->noteUploadAck(p,tick,session.get());};
   burst(14);assert(!next.bytes);
   next.quicReplyNs=tick-1;h->receiveServiceAtNs=tick;burst(14);assert(!next.bytes);
   h->receiveServiceAtNs=now;session->generation++;burst(14);assert(!next.bytes);
   session->generation--;burst(13);assert(!h->transferFlowIndex && next.bytes==15600);
   burst(1);assert(h->transferFlowIndex==1 && next.uploadAckBytes==16800 && !memcmp(h->transferPeer,other.address,6));
  }
  {
   auto handoff=n;
   for(auto &flow:handoff.transferFlows)flow={};
   memcpy(handoff.transferPeer,remote,6);handoff.transferAtNs=now;
   memcpy(udp,other.address,6);memcpy(udp+6,local,6);
   udp[62]=0xc5;
   handoff.noteTransferPacket(udp,sizeof(udp),false,now+1);
   udp[62]=0x40;
   const auto expiry=now+SharedNativeDiscovery::RetargetIntervalNs;
   handoff.noteTransferPacket(udp,sizeof(udp),false,expiry-1);
   assert(!memcmp(handoff.transferPeer,remote,6) && handoff.transferAtNs==now);
   for(unsigned i=0;i<14;++i)handoff.noteTransferPacket(udp,sizeof(udp),false,expiry+i);
   assert(handoff.transferRecent(expiry+14) && !memcmp(handoff.transferPeer,other.address,6));
   for(auto &flow:handoff.transferFlows){
    memcpy(flow.peer,other.address,6);flow.at=expiry;flow.ports=123;
   }
   memcpy(udp,remote,6);udp[62]=0xc5;
   handoff.noteTransferPacket(udp,sizeof(udp),false,expiry+15);
   for(const auto &flow:handoff.transferFlows)assert(flow.ports==123);
   memcpy(udp,local,6);memcpy(udp+6,other.address,6);
  }
  udp[62]=0x40;
  for(unsigned i=0;i<14;++i)n.noteTransferPacket(udp,sizeof(udp),true,now);
  assert(!n.transferRecent(now)); // A short header alone cannot identify a flow.
  udp[62]=0xc5;
  for(unsigned i=0;i<14;++i)n.noteTransferPacket(udp,sizeof(udp),true,now);
  assert(!n.transferRecent(now)); // Repeated Initial packets do not count as bulk.
  udp[62]=0x40;
  for(unsigned i=0;i<13;++i)n.noteTransferPacket(udp,sizeof(udp),true,now);
  assert(!n.transferRecent(now));
  n.noteTransferPacket(udp,sizeof(udp),true,now);
  assert(n.transferRecent(now)&&!memcmp(n.transferPeer,other.address,6));
  {
   auto sample=n;
   auto &flow=sample.transferFlows[sample.transferFlowIndex];
   RawRxMetadata rx;rx.rateValid=true;rx.rateFlags=(1u<<8)|7;rx.ampdu=true;
   sample.noteTransferPacket(udp,sizeof(udp),true,now,&rx);
   assert(flow.rxHt==1 && flow.rxAmpdu==1 && flow.rxLastRate==rx.rateFlags);
   assert(sample.receiveServiceAtNs==now);
   assert(!flow.rxHt40);rx.ampdu=false;rx.rateFlags|=1u<<11;
   sample.noteTransferPacket(udp,sizeof(udp),true,now,&rx);
   rx.rateFlags=(1u<<26)|(1u<<11);
   sample.noteTransferPacket(udp,sizeof(udp),true,now,&rx);
   rx.rateFlags=13;sample.noteTransferPacket(udp,sizeof(udp),true,now,&rx);
   rx.rateValid=false;sample.noteTransferPacket(udp,sizeof(udp),true,now,&rx);
   assert(flow.rxHt==2 && flow.rxHt40==1 && flow.rxVht==1 && flow.rxOtherRate==1 && flow.rxAmpdu==1 && flow.rxLastRate==13);
   sample.preferWideDiscovery=sample.wide80=true;sample.radioChannel=149;
   rx.rateFlags=0x0c00c819;rx.rateValid=rx.ampdu=true;
   for(unsigned i=0;i<16;++i)sample.noteTransferPacket(udp,sizeof(udp),true,now,&rx);
   const auto afterGap=now+480000000;
   sample.noteTransferPacket(udp,sizeof(udp),true,afterGap,&rx);
   assert(flow.sparseReceiveNs==afterGap && sample.sparseReceiveCurrent(afterGap));
   assert(!sample.sparseReceiveCurrent(afterGap+2*flow.downloadFeedback.CycleNs));
   uint8_t descriptor[48]={};descriptor[5]=1u<<5;
   assert(decodeRawRx(descriptor,sizeof(descriptor),true).ampdu);
   assert(!decodeRawRx(descriptor,47,true).ampdu && !decodeRawRx(descriptor,sizeof(descriptor),false).ampdu);
  }
  NativeDiscoverySession::Packet quicReply;
  quicReply.length=sizeof(udp);memcpy(quicReply.bytes,udp,sizeof(udp));
  auto reply=quicReply.bytes;
  memcpy(reply,other.address,6);memcpy(reply+6,local,6);
  for(unsigned i=0;i<2;++i){reply[54+i]=udp[56+i];reply[56+i]=udp[54+i];}
  {
   const auto saved=other.channels;
   const auto savedClock=n.epochHostNs;
   const auto savedGp2=n.epochGp2;
   n.epochHostNs=now;n.epochGp2=gp2;
   for(unsigned i=0;i<other.channels.count;++i)other.channels.entries[i]=entry(i==8?6:149);
   assert(n.sparseQuicOffer(reply,quicReply.length,now));
   ++reply[57];reply[62]=0xc5;assert(n.sparseQuicOffer(reply,quicReply.length,now));
   reply[66]=0;assert(!n.sparseQuicOffer(reply,quicReply.length,now));reply[66]=1;
   reply[62]=0x40;--reply[57];
   ++reply[57];assert(!n.sparseQuicOffer(reply,quicReply.length,now));--reply[57];
   other.channels.entries[7]=entry(6);assert(n.sparseQuicOffer(reply,quicReply.length,now));
   for(unsigned i=0;i<4;++i)other.channels.entries[i]=entry(6);
   assert(!n.sparseQuicOffer(reply,quicReply.length,now));
   other.channels=saved;n.epochHostNs=savedClock;n.epochGp2=savedGp2;
  }
  assert(n.quicTx(quicReply,now));
  auto small=quicReply;small.length=86;small.bytes[18]=0;small.bytes[19]=32;
  small.bytes[58]=0;small.bytes[59]=32;
  assert(n.shortBulkUnicast(small,now) && !n.shortBulkUnicast(quicReply,now));
  small.bytes[62]|=0x80;assert(!n.shortBulkUnicast(small,now));small.bytes[62]&=0x7f;
  ++small.bytes[55];assert(!n.shortBulkUnicast(small,now));
  ++reply[57];assert(!n.quicTx(quicReply,now));--reply[57];
  ++reply[59];assert(!n.quicTx(quicReply,now));--reply[59];
  assert(!n.quicTx(quicReply,now+n.RetargetIntervalNs));
  // The recorded iPhone responds on this port pair after an earlier TCP exchange.
  assert(nativePeerIpv6FromMac(local,reply+22)&&nativePeerIpv6FromMac(other.address,reply+38));
  {
   auto pendingCopy=std::make_unique<NativeDiscoverySession>(d);auto &pending=*pendingCopy;
   auto native=n;native.radioChannel=149;native.ticket.homePhy=0;
   native.epochHostNs=now;native.epochGp2=gp2;
   auto &entries=native.peers.peers[1].channels.entries;
   const uint8_t sparse[]={165,165,149,0,0,0,0,165,6,165,149,165,0,0,0,165};
   for(unsigned i=0;i<16;++i)entries[i]=entry(sparse[i]);
   assert(pending.offer(reply,quicReply.length,now) && pending.offer(reply,quicReply.length,now));
   unsigned open=0,shortTail=0,predicted=0;
   for(unsigned us=0;us<1048576;us+=1024){
    const auto at=now+uint64_t(us)*1000;uint32_t left=0;
    const bool in=native.dataVisitDelay(reply,gp2+us,at,0,&left)==0;
    const bool extended=native.bulkTxVisitFits(pending,0,gp2+us,at);
    assert(extended==(in && left>=48*1024));
    if(extended)++open;else if(in)++shortTail;
    if(!in && native.bulkTxVisitFits(pending,0,gp2+us,at,5000))++predicted;
   }
   assert(open && shortTail && predicted);
   {
    auto idle=native;
    idle.advertisedSlots=1;idle.advertisedAwZeroGp2=gp2;
    auto probe=quicReply;probe.bytes[62]=0xc5;probe.sparseQuic=true;
    auto &f=idle.transferFlows[idle.transferFlowIndex];f.uploadAckBytes=0;f.lastBulkRxNs=0;
    auto handshake=probe;
    handshake.bytes[62]=0xe0;
    memset(handshake.bytes+67,0,2);handshake.bytes[69]=20;
    assert(quicHandshake(handshake.bytes+62,idle.quicPayload(handshake.bytes,handshake.length)));
    assert(!quicHandshake(handshake.bytes+62,27));
    assert(!idle.sparseQuicOffer(handshake.bytes,handshake.length,now));
    auto v2=handshake;v2.bytes[62]=0xf0;
    const uint8_t v2Version[]={0x6b,0x33,0x43,0xcf};
    memcpy(v2.bytes+63,v2Version,sizeof(v2Version));
    assert(quicHandshake(v2.bytes+62,idle.quicPayload(v2.bytes,v2.length)));
    SharedNativeDiscovery::TransferFlow *replyFlow=nullptr;
    for(auto &candidate:idle.transferFlows)
     if(candidate.quic && candidate.ports==idle.quicPorts(reply,false) &&
        !memcmp(candidate.peer,reply,6))replyFlow=&candidate;
    assert(replyFlow);
    replyFlow->quicReplyNs=now;
    assert(idle.sparseQuicOffer(handshake.bytes,handshake.length,now));
    assert(idle.sparseQuicOffer(v2.bytes,v2.length,now));
    ++v2.bytes[57];
    assert(!idle.sparseQuicOffer(v2.bytes,v2.length,now));
    auto mixedCopy=std::make_unique<NativeDiscoverySession>(d);auto &mixed=*mixedCopy;auto unrelated=probe;unrelated.bytes[62]=0; // different flow to same peer
    ++unrelated.bytes[55];
    assert(mixed.offer(unrelated.bytes,unrelated.length,now) && mixed.offer(probe.bytes,probe.length,now,true));
    unsigned opportunities=0,closed=0;
    for(unsigned us=0;us<1048576;us+=512){
     const auto at=now+uint64_t(us)*1000;const auto clock=gp2+us;
     if(!idle.advertisedDelay(clock))continue;
     uint32_t remaining=0;unsigned index=0;
     const auto delay=idle.dataVisitDelay(reply,clock,at,0,&remaining,&probe);
     if(delay==idle.NoVisit){++closed;continue;}
     assert(!delay && remaining<=PeerMulticastWindow::IdleAwStartUs);
     assert(idle.selectWindow(idle.startedWindow,mixed,clock,at,1,0,index)==0 && index==1);
     auto retry=probe;retry.softwareRetries=1;
     assert(quicInitial(retry.bytes+62,idle.quicPayload(retry.bytes,retry.length)));
     assert(idle.dataVisitDelay(reply,clock,at,0,nullptr,&retry)==0);
     assert(idle.dataVisitDelay(reply,clock,at,0,nullptr,&handshake)==0);
     handshake.softwareRetries=1;
     assert(idle.dataVisitDelay(reply,clock,at,0,nullptr,&handshake)==0);
     replyFlow->quicReplyNs=0;
     assert(idle.dataVisitDelay(reply,clock,at,0,nullptr,&handshake)==idle.NoVisit);
     replyFlow->quicReplyNs=now;
     auto ordinary=retry;ordinary.bytes[62]=0x40;
     assert(idle.dataVisitDelay(reply,clock,at,0,nullptr,&ordinary)==idle.NoVisit);
     ordinary=probe;ordinary.sparseQuic=false;
     assert(idle.dataVisitDelay(reply,clock,at,0,nullptr,&ordinary)==idle.NoVisit);
     ++opportunities;
    }
    assert(opportunities && closed);
   }
   {
    auto rx=native;auto emptyCopy=std::make_unique<NativeDiscoverySession>(d);auto &empty=*emptyCopy;empty.txCount=0;
    auto &flow=rx.transferFlows[rx.transferFlowIndex];
    rx.preferWideDiscovery=true;flow.bulkRxChannel=149;flow.lastBulkRxNs=now;flow.wideRxBytes=rx.BulkTransferBytes;
    auto feedback=small;--feedback.bytes[55];memcpy(feedback.bytes+22,reply+22,32);
    bool sawLong=false,sawTail=false,sawClosed=false,sawUpcomingFeedback=false;
    bool measuredReceiveGrant=false;
    auto feedbackQueue=std::make_unique<NativeDiscoverySession>(empty);
    assert(feedbackQueue->offer(feedback.bytes,feedback.length,now));
    using Event=ItlP2p::ListenerTimeEvent;
    for(unsigned us=0;us<1048576;us+=1024){
     const auto at=now+uint64_t(us)*1000;const auto clock=gp2+us;
     uint32_t left=0;bool in=rx.dataVisitDelay(flow.peer,clock,at,0,&left,nullptr,true)==0;
     assert(rx.receiveWindowRemaining(empty,clock,at)==(in?left:0));
     const bool fits=in && left>=(Event::BulkTxTu+Event::DurationTu)*1024;
     assert(rx.bulkTxVisitFits(empty,0,clock,at)==fits);
     constexpr unsigned lead=5000;
     const unsigned remaining=rx.receiveWindowRemaining(empty,clock+lead,at+uint64_t(lead)*1000);
     if(remaining>=Event::BulkTxTu*1024 && remaining<(Event::BulkTxTu+Event::DurationTu)*1024-lead){
      assert(!rx.receiveGrantFits(empty,clock,at,lead));
      flow.rxAmpdu=1;
      assert(rx.receiveGrantFits(empty,clock,at,lead));
      flow.rxAmpdu=0;
      measuredReceiveGrant=true;
     }
     if(!in){
      sawClosed=true;
      if(rx.bulkTxVisitFits(*feedbackQueue,0,clock,at,0,true)){
       assert(!rx.bulkTxVisitFits(*feedbackQueue,0,clock,at));
       sawUpcomingFeedback=true;
      }
      continue;
     }
     if(!fits){sawTail=true;continue;}
     if(sawLong)continue;
     sawLong=true;
     {
      auto test=std::make_unique<SharedNativeDiscovery>(rx);
      auto &f=test->transferFlows[test->transferFlowIndex];
      test->wide80=true;f.sparseReceiveNs=at;test->advertisedAwZeroGp2=clock;
      f.quicReopening=true;
      test->noteExtraReceiveGrant(1,clock,at);assert(!f.extraGrantNs);
      f.quicReopening=false;
      test->noteExtraReceiveGrant(1,clock,at);assert(test->extraReceiveSlot(1,clock,clock,at)==1);
      f.extraGrantNs=0;
      f.quic=false;f.tcpInbound=true;
      Event grant;grant.ticket=test->ticket;grant.count=1;
      auto &v=grant.events[0];v.uidKnown=v.starts=1;v.uid=42;v.phase=Event::Running;v.startNs=at;v.startGp2=clock;
      Event::word(v.add+8,9);Event::word(v.add+28,Event::BulkTxTu);
      auto busy=std::make_unique<NativeDiscoverySession>(empty);busy->txCount=3;
      assert(test->receiveGrantCurrent(empty,grant,at) && test->receiveGrantCurrent(*busy,grant,at));
      assert(!test->receiveGrantCurrent(*busy,grant,at+1));
      Event::word(v.add+28,Event::DurationTu);assert(!test->receiveGrantCurrent(*busy,grant,at));
      Event::word(v.add+28,Event::BulkTxTu);v.ends=1;assert(!test->receiveGrantCurrent(*busy,grant,at));v.ends=0;
      ++grant.ticket.serial;assert(!test->receiveGrantCurrent(*busy,grant,at));
      test->bulkStartRefused(at);
      assert(!test->receiveBulkRetryReady(at) && test->receiveBulkRetryReady(at+65536000));
      test->bulkStartRefused(at+65536000);assert(!test->receiveBulkRetryReady(at+131072000));
      test->noteExtraReceiveGrant(2,clock,at);assert(!f.extraGrantNs); // occupied
      test->noteExtraReceiveGrant(1,clock,at);
      assert(f.extraGrantNs==at && test->extraReceiveSlot(1,clock,clock,at)==1);
      assert(!test->extraReceiveSlot(2,clock,clock,at));
      assert(!test->extraReceiveSlot(1,clock+3000,clock,at));
      assert(!test->extraReceiveSlot(1,clock,clock,at+2*SharedNativeDiscovery::UploadFeedback::CycleNs));
      ++f.extraGrantChannel;assert(!test->extraReceiveSlot(1,clock,clock,at));
     }
     auto queuedCopy=std::make_unique<NativeDiscoverySession>(empty);auto &queued=*queuedCopy;assert(queued.offer(feedback.bytes,feedback.length,at));
     assert(rx.bulkTxVisitFits(queued,0,clock,at));
     auto discovery=quicReply;discovery.bytes[62]=0xc5;++discovery.bytes[55];
     auto contention=std::make_unique<NativeDiscoverySession>(empty);
     assert(contention->offer(discovery.bytes,discovery.length,at) && contention->offer(feedback.bytes,feedback.length,at));
     unsigned chosen=0;
     assert(rx.selectWindow(rx.startedWindow,*contention,clock,at,42,0,chosen,true)==0 && chosen==1);
     assert(rx.selectWindow(rx.startedWindow,*contention,clock,at,42,0,chosen,false)==0 && chosen==0);
     auto otherFlow=queued;++otherFlow.tx[otherFlow.txHead].bytes[55];
     assert(!rx.bulkTxVisitFits(otherFlow,0,clock,at));
     assert(rx.controlBulkVisitFits(otherFlow,clock,at,0));
     auto onTuple=std::make_unique<NativeDiscoverySession>(empty);
     auto handshake=quicReply;handshake.bytes[62]=0xc5;
     assert(onTuple->offer(handshake.bytes,handshake.length,at));
     assert(!rx.bulkTxVisitFits(*onTuple,0,clock,at,0,true));
     assert(!rx.receiveGrantFits(*onTuple,clock,at,0,true));
     flow.rxAmpdu=1;
     assert(rx.receiveGrantFits(*onTuple,clock,at,0,true));
     assert(rx.controlBulkVisitFits(*onTuple,clock,at,0));
     flow.rxAmpdu=0;
     auto noRx=rx;noRx.transferFlows[noRx.transferFlowIndex].lastBulkRxNs=0;
     assert(!noRx.controlBulkVisitFits(otherFlow,clock,at,0));
     Event lease;lease.ticket=rx.ticket;lease.count=1;auto &v=lease.events[0];
     Event::word(v.add+8,9);Event::word(v.add+28,Event::DurationTu);
     v.uidKnown=v.starts=1;v.phase=Event::Running;v.uid=42;v.startNs=at-1000;
     assert(!rx.awaitReceiveFeedback(queued,lease,at));
     assert(rx.awaitReceiveFeedback(empty,lease,at) && rx.awaitReceiveFeedback(empty,lease,at));
     assert(rx.feedbackHolds==1 && rx.feedbackHoldStartNs==v.startNs);
     assert(!rx.awaitReceiveFeedback(empty,lease,v.startNs+Event::DurationTu*1024000ull));
     v.phase=Event::Ended;assert(!rx.awaitReceiveFeedback(empty,lease,at));v.phase=Event::Running;
     Event::word(v.add+8,4);assert(!rx.awaitReceiveFeedback(empty,lease,at));Event::word(v.add+8,9);
     ++lease.ticket.generation;assert(!rx.awaitReceiveFeedback(empty,lease,at));
     rx.bulkStartRefused(at);assert(!rx.bulkTxVisitFits(empty,0,clock,at));rx.bulkRetryNs=0;
     auto retry=std::make_unique<SharedNativeDiscovery>(rx);
     auto &file=retry->transferFlows[retry->transferFlowIndex];
     retry->wide80=true;file.lastBulkRxNs=file.sparseReceiveNs=at;file.rxAmpdu=1;
     retry->bulkRetryNs=at+SharedNativeDiscovery::UploadFeedback::CycleNs;
     retry->uploadBulkRetryNs=at+1;
     assert(!retry->receiveGrantFits(empty,clock,at,0,true));
     retry->uploadBulkRetryNs=at;
     assert(retry->receiveGrantFits(empty,clock,at,0,true));
     auto dense=std::make_unique<SharedNativeDiscovery>(*retry);
     auto &recent=dense->transferFlows[dense->transferFlowIndex];
     recent.sparseReceiveNs=0;recent.bytes=recent.wideRxBytes=dense->BulkTransferBytes;
     assert(!dense->receiveBulkRetryReady(at));
     recent.lastBulkRxNs=at+1;assert(dense->receiveBulkRetryReady(at+1));
     assert(!dense->receiveBulkRetryReady(at+65536001));
     recent.rxAmpdu=0;assert(!dense->receiveBulkRetryReady(at+1));
     retry->bulkFeedbackAcked(16,at);retry->bulkFeedbackAcked(32,at-1);
     assert(retry->uploadBulkRetryNs==at && !retry->feedbackRecoveries);
     retry->bulkFeedbackAcked(32,at);
     assert(!retry->uploadBulkRetryNs && retry->feedbackRecoveries==1);
     retry->bulkStartRefused(at+1);
     assert(retry->uploadBulkRetryNs==at+1+65536000);
     retry->bulkStartRefused(at+1+65536000);
     assert(retry->uploadBulkRetryNs==retry->bulkRetryNs);
     flow.bulkRxChannel=157;assert(!rx.receiveWindowRemaining(empty,clock,at));flow.bulkRxChannel=149;
     auto detached=rx;detached.ticket.homePhy=ItlP2p::Invalid;assert(!detached.receiveWindowRemaining(empty,clock,at));
    }
    assert(sawLong && sawTail && sawClosed && sawUpcomingFeedback && measuredReceiveGrant);
    auto copy=std::make_unique<SharedNativeDiscovery>(rx);auto &waiting=*copy;waiting.transferAtNs=0;waiting.transferFlows[waiting.transferFlowIndex]={};
    auto &w=waiting.reply;memcpy(w.peer,flow.peer,6);w.acked=w.offered=now;w.channel=149;
    assert(waiting.replyPending(empty,now) && !waiting.replyPending(*feedbackQueue,now));
    assert(!waiting.replyPending(empty,now+waiting.RetargetIntervalNs));
    w.channel=157;assert(!waiting.replyPending(empty,now));w.channel=149;
    bool grant=false;
    for(unsigned us=0;us<1048576;us+=1024){
     const auto at=now+uint64_t(us)*1000;uint32_t left=0;
     const auto delay=waiting.dataVisitDelay(w.peer,gp2+us,at,0,&left);
     assert(waiting.receiveWindowRemaining(empty,gp2+us,at)==(delay?0:left));
     grant|=waiting.receiveGrantFits(empty,gp2+us,at,0);
    }
    assert(grant);waiting.forgetPeerFlows(flow.peer);assert(!waiting.replyPending(empty,now));
    // Replay the C231 Companion Link and AirDrop opens with no active file transfer.
    NativeDiscoverySession::Packet syn;
    syn.length=74;
    memcpy(syn.bytes,reply,54);
    syn.bytes[18]=0;syn.bytes[19]=20;syn.bytes[20]=6;
    syn.bytes[54]=0xc8;syn.bytes[55]=0xf5;syn.bytes[56]=0xdf;syn.bytes[57]=0x71;
    memset(syn.bytes+58,0xff,4);syn.bytes[66]=0x50;syn.bytes[67]=2;
    auto airDrop=syn;airDrop.bytes[56]=0x22;airDrop.bytes[57]=0x42;
    uint64_t openAt=0;uint32_t openClock=0;
    assert(empty.offer(syn.bytes,syn.length,now));
    for(unsigned us=0;us<1048576;us+=1024){
     const auto at=now+uint64_t(us)*1000;
     const auto clock=gp2+us;
     if(waiting.bulkTxVisitFits(empty,0,clock,at)){openAt=at;openClock=clock;break;}
    }
    empty.txCount=0;
    assert(openAt && !waiting.receiveGrantFits(empty,openClock,openAt,0));
    waiting.noteSubmittedSyn(empty,syn,openAt);
    waiting.noteSubmittedSyn(empty,airDrop,openAt);
    assert(waiting.synSubmitted==2 && waiting.synHeaders[0].submittedNs==openAt);
    assert(waiting.synHeaders[0].length==syn.length-54 && !memcmp(waiting.synHeaders[0].tcp,syn.bytes+54,syn.length-54));
    assert(waiting.synWaitStarts==1 && waiting.receiveGrantFits(empty,openClock,openAt,0));
    auto &registered=empty.peers[empty.peerIndex(syn.bytes)];
    registered.retiring=true;assert(!waiting.receiveWindowRemaining(empty,openClock,openAt));registered.retiring=false;
    waiting.transferAtNs=openAt;assert(!waiting.receiveWindowRemaining(empty,openClock,openAt));waiting.transferAtNs=0;
    assert(!waiting.receiveWindowRemaining(empty,openClock,openAt+SharedNativeDiscovery::UploadFeedback::CycleNs));
    waiting.radioChannel=157;assert(!waiting.receiveWindowRemaining(empty,openClock,openAt));waiting.radioChannel=149;
    ++waiting.modelEpoch;assert(!waiting.receiveWindowRemaining(empty,openClock,openAt));--waiting.modelEpoch;
    uint8_t answer[74];memcpy(answer,syn.bytes,sizeof(answer));
    memcpy(answer,local,6);memcpy(answer+6,syn.bytes,6);
    memcpy(answer+54,syn.bytes+56,2);memcpy(answer+56,syn.bytes+54,2);
    answer[67]=0x12;answer[65]=1;
    waiting.noteTransferPacket(answer,sizeof(answer),true,openAt+1);
    assert(waiting.receiveGrantFits(empty,openClock,openAt+1,0));
    answer[65]=0; // The matching SYN-ACK wraps the sequence and may arrive before TX completion.
    waiting.noteTransferPacket(answer,sizeof(answer),true,openAt+2);
    assert(waiting.synWaitReplies==1 && !waiting.receiveGrantFits(empty,openClock,openAt+2,0));
    waiting.noteSubmittedSyn(empty,airDrop,openAt+3);
    assert(waiting.receiveGrantFits(empty,openClock,openAt+3,0));
    memcpy(answer+54,airDrop.bytes+56,2);answer[67]=0x14;
    waiting.noteTransferPacket(answer,sizeof(answer),true,openAt+4);
    assert(waiting.synWaitReplies==1 && !waiting.receiveGrantFits(empty,openClock,openAt+4,0));
    waiting.noteSubmittedSyn(empty,airDrop,openAt+5);
    answer[67]=0x12;
    memcpy(answer+56,airDrop.bytes+54,2);
    uint8_t hello[74+517]={};
    memcpy(hello,airDrop.bytes,74);memset(hello+58,0,4);
    hello[18]=2;hello[19]=25;hello[67]=0x18;
    hello[74]=22;hello[75]=3;hello[79]=1;
    waiting.noteTransferPacket(hello,sizeof(hello),false,openAt+6);
    assert(!waiting.reply.opening); // No valid SYN-ACK yet.
    waiting.noteTransferPacket(answer,sizeof(answer),true,openAt+7);
    ++hello[55];waiting.noteTransferPacket(hello,sizeof(hello),false,openAt+8);--hello[55];
    assert(!waiting.reply.opening);
    waiting.noteTransferPacket(hello,sizeof(hello),false,openAt+9);
    assert(waiting.reply.opening && waiting.reply.tail==517);
    answer[67]=0x10;answer[64]=2;answer[65]=5;
    // C255: the first cumulative ACK was observable only after one full schedule.
    const auto lateAck=openAt+1083000000ULL;
    waiting.noteTransferPacket(answer,sizeof(answer),true,lateAck);
    assert(waiting.replyPending(empty,lateAck));
    assert(!waiting.replyPending(empty,openAt+9+2*SharedNativeDiscovery::UploadFeedback::CycleNs));
    waiting.forgetPeerFlows(flow.peer);
    assert(!waiting.receiveGrantFits(empty,openClock,openAt+6,0));
    assert(!rx.receiveWindowRemaining(empty,gp2+1048576,now+SharedNativeDiscovery::UploadFeedback::CycleNs));
    const auto cycle=SharedNativeDiscovery::UploadFeedback::CycleNs;
    auto recovery=std::make_unique<SharedNativeDiscovery>(rx);
    auto &recovering=recovery->transferFlows[recovery->transferFlowIndex];
    recovering.rxAmpdu=1;recovering.uploadAckBytes=0;
    recovery->advertisedSlots=0xffff;
    // Replay fresh advertisements while the peer is quiet past the
    // first sequence. Reuse timing offsets so both clocks remain in phase.
    recovery->epochHostNs+=2*cycle;
    recovery->modelHostNs=now+2*cycle;
    auto &clockPeer=recovery->peers.peers[1];
    assert(!memcmp(clockPeer.address,recovering.peer,6));
    unsigned recoveryWindows=0;
    for(unsigned us=0;us<1048576;us+=1024){
     const auto at=now+2*cycle+uint64_t(us)*1000;
     const auto clock=gp2+us;
     uint32_t common=0;
     if(recovery->dataVisitDelay(recovering.peer,clock,at,0,&common))continue;
     assert(recovery->receiveWindowRemaining(empty,clock,at)==common);
     assert(!recovery->receiveWindowRemaining(empty,clock,at,&feedback));
     {
      const auto saved=recovering;
      recovering.quic=false;recovering.tcpInbound=true;recovering.rxAmpdu=0;
      recovering.ports=(61970u<<16)|8770;recovering.bytes=recovery->BulkTransferBytes;
      recovering.tail=4224336519u;recovering.ackedTcpTail=4224330807u;
      assert(!recovery->receiveWindowRemaining(empty,clock,at));
      recovering.rxGapAckNs=now;
      assert(recovery->receiveWindowRemaining(empty,clock,at)==common);
      assert(!recovery->receiveWindowRemaining(empty,clock,at,&feedback));
      assert(!recovering.tcpGapCurrent(now+3*cycle));
      recovering.ackedTcpTail=recovering.tail;assert(!recovering.tcpGapCurrent(at));
      recovering.tail=128;recovering.ackedTcpTail=0xffffff00u;assert(recovering.tcpGapCurrent(at));
      recovering.ackedTcpTail=129;assert(!recovering.tcpGapCurrent(at));
      recovering.tcpInbound=false;recovering.ackedTcpTail=128;
      recovering.peerTcpAck=0xffffff00u;recovering.uploadAckBytes=recovery->BulkTransferBytes;
      recovering.homeUploadAckNs=at-cycle;recovering.txFeedbackNs=at;
      const auto oldWidth=recovery->wide80;const auto oldChannel=recovery->radioChannel;
      recovery->wide80=true;recovery->radioChannel=149;
      assert(recovery->receiveWindowRemaining(empty,clock,at)==common);
      assert(!recovery->receiveWindowRemaining(empty,clock,at,&feedback));
      empty.txCount=1;assert(!recovery->receiveWindowRemaining(empty,clock,at));empty.txCount=0;
      recovering.peerTcpAck=128;assert(!recovery->receiveWindowRemaining(empty,clock,at));
      recovering.peerTcpAck=129;assert(!recovery->receiveWindowRemaining(empty,clock,at));
      recovering.peerTcpAck=1;recovering.txFeedbackNs=at-cycle;
      assert(!recovery->receiveWindowRemaining(empty,clock,at));
      recovery->wide80=oldWidth;recovery->radioChannel=oldChannel;
      recovering=saved;
     }
     recovering.quicReopening=true;assert(!recovery->receiveWindowRemaining(empty,clock,at));
     recovering.quicReopening=false;
     recovering.rxAmpdu=0;assert(!recovery->receiveWindowRemaining(empty,clock,at));
     recovering.rxAmpdu=1;
     recovering.uploadAckBytes=recovery->BulkTransferBytes;
     assert(!recovery->receiveWindowRemaining(empty,clock,at));
     recovering.uploadAckBytes=0;
     const auto advertising=recovery->advertisedSlots;
     recovery->advertisedSlots=0;
     assert(!recovery->receiveWindowRemaining(empty,clock,at));
     recovery->advertisedSlots=advertising;
     ++recoveryWindows;
    }
    assert(recoveryWindows);
    assert(!recovery->receiveWindowRemaining(empty,gp2+1048576,now+3*cycle));
   }
   {
    auto test=native;test.radioChannel=165;test.advertisedSlots=0x0707;
    test.advertisedAwZeroGp2=gp2;test.transferFlows[test.transferFlowIndex].uploadAckBytes=test.BulkTransferBytes;
    assert(test.confirmedUpload(reply,quicReply.length,now));
    unsigned reused=0,away=0,lookahead=0;
    for(unsigned us=0;us<1048576;us+=1024){
     const auto at=now+uint64_t(us)*1000;const auto clock=gp2+us;
     if(!test.advertisedDelay(clock))continue;
     assert(test.dataVisitDelay(reply,clock,at,0)==test.NoVisit);
     uint32_t left=0;
     const auto delay=test.dataVisitDelay(reply,clock,at,0,&left,&quicReply);
     if(delay){
      ++away;
      const auto horizon=ItlP2p::ListenerTimeEvent::DataReceiveLookaheadUs;
      unsigned selected=0;
      const auto prediction=test.selectWindow(test.requestWindow,pending,clock,at,0,horizon,selected);
      if(prediction && prediction<=horizon && test.advertisedDelay(clock+prediction)){
       assert(test.selectWindow(test.startedWindow,pending,clock+prediction,at+uint64_t(prediction)*1000,42,0,selected)==0);
       ++lookahead;
      }
      continue;
     }
     ++reused;assert(left>2000);
     if(reused==1){
      auto mixedCopy=std::make_unique<NativeDiscoverySession>(d);auto &mixed=*mixedCopy;
      auto otherFlow=quicReply;++otherFlow.bytes[55];
      assert(mixed.offer(otherFlow.bytes,otherFlow.length,at) && mixed.offer(reply,quicReply.length,at));
      unsigned ready=0;
      assert(test.selectWindow(test.requestWindow,mixed,clock,at,0,0,ready)==0 && ready==1);
      assert(test.selectWindow(test.startedWindow,mixed,clock,at,42,0,ready)==0 && ready==1);
      const auto savedSlots=test.advertisedSlots;test.advertisedSlots=0xffff;
      assert(test.selectWindow(test.startedWindow,mixed,clock,at,42,0,ready,true)==0 && ready==1);
      assert(test.selectWindow(test.startedWindow,mixed,clock,at,42,0,ready,false,true)==0 && ready==1);
      assert(test.selectWindow(test.startedWindow,mixed,clock,at,42,0,ready,false)==0 && ready==0);
      auto probe=otherFlow;probe.length=74;
      probe.bytes[18]=0;probe.bytes[19]=20;probe.bytes[20]=6;
      probe.bytes[56]=0x22;probe.bytes[57]=0x42;probe.bytes[66]=0x50;probe.bytes[67]=2;
      mixed.tx[mixed.txHead]=probe;mixed.tx[mixed.txHead].at=at;
      assert(test.airDropTcpHeaderFlags(probe)==2);
      assert(test.selectWindow(test.startedWindow,mixed,clock,at,42,0,ready,true)==0 && ready==1);
      assert(test.selectWindow(test.startedWindow,mixed,clock,at,42,0,ready,false,true)==0 && ready==1);
      assert(test.selectWindow(test.startedWindow,mixed,clock,at,42,0,ready,false)==0 && ready==0);
      constexpr auto age=SharedNativeDiscovery::UploadFeedback::CycleNs/2;
      static_assert(age<NativeDiscoverySession::QueuedLifetimeNs,"opportunity must precede expiry");
      assert(at>age);mixed.tx[mixed.txHead].at=at-age;
      assert(test.selectWindow(test.startedWindow,mixed,clock,at,42,0,ready,true)==0 && ready==0);
      assert(test.selectWindow(test.startedWindow,mixed,clock,at,42,0,ready,false,true)==0 && ready==1);
      test.advertisedSlots=savedSlots;
      mixed.tx[mixed.txHead]=quicReply;mixed.tx[mixed.txHead].at=at;
      mixed.tx[mixed.txHead].softwareRetries=1;
      assert(test.selectWindow(test.startedWindow,mixed,clock,at,42,0,ready)==0 && ready==0);
      assert(!test.bulkTxPacket(mixed.tx[mixed.txHead],at));
      // An unrelated packet to the same peer cannot hide a server's TLS reply.
      auto server=std::make_unique<NativeDiscoverySession>(d);
      uint8_t syn[74]={};memcpy(syn+6,reply,6);syn[20]=6;syn[19]=20;
      syn[54]=0xfc;syn[55]=0x89;syn[56]=0x22;syn[57]=0x42;syn[66]=0x50;syn[67]=2;
      server->notePeerHandshake(syn,sizeof(syn),true,at);
      auto tls=quicReply;tls.bytes[20]=6;tls.bytes[54]=0x22;tls.bytes[55]=0x42;
      tls.bytes[56]=0xfc;tls.bytes[57]=0x89;tls.bytes[66]=0x50;tls.bytes[67]=0x18;
      assert(server->offer(otherFlow.bytes,otherFlow.length,at) && server->offer(tls.bytes,tls.length,at));
      auto &out=server->tx[(server->txHead+1)%server->QueueCapacity];out.softwareRetries=1;
      assert(test.serviceReply(*server,out,at) && !test.serviceReply(*server,out,at+server->TransferFlowLifetimeNs));
      assert(test.selectWindow(test.startedWindow,*server,clock,at,42,0,ready)==0 && ready==1);
      assert(test.nextFlowPacket(*server,ready,at)==1);
      test.claimedTx=out;test.dataPrepared=true;
      assert(encodeData(out.bytes,out.length,local,0,0,test.frame,sizeof(test.frame),test.frameBytes)==DataError::Ok);
      assert(test.dataWindowCurrent(clock,at,&left,server.get()) && left>2000);
      ++syn[55];server->notePeerHandshake(syn,sizeof(syn),true,at);
      assert(!test.dataWindowCurrent(clock,at,&left,server.get()));
      --syn[55];server->notePeerHandshake(syn,sizeof(syn),true,at);
      out.bytes[67]=0x14;assert(!test.serviceReply(*server,out,at));
      out.bytes[67]=0x12;assert(test.serviceReply(*server,out,at));
      server->peers[server->peerIndex(out.bytes)].retiring=true;
      assert(!test.serviceReply(*server,out,at));
      const auto waitUs=test.uploadCreditWaitUs(reply,at);
      const auto opening=test.uploadCreditWaitUs(reply,at,true);
      assert(opening<=waitUs && test.tcpCreditWaitUs(reply,at)==(opening<=32768?opening:32768));
      assert(waitUs>16*1024 && waitUs<=1048576+16*1024);
      SharedFollowerWindow creditWindow;
      const auto estimate=test.epochGp2+uint32_t((at-test.epochHostNs)/1000);
      const auto *creditPeer=peerTableFind(test.peers,reply);
      assert(creditPeer && creditWindow.resolvePeer(*creditPeer,estimate,test.radioChannel));
      unsigned openings=0,expected=0;
      for(unsigned i=1;i<=kChannelSequenceSlots && openings<2;++i){
       if(!(creditWindow.slots&(1u<<((creditWindow.aw/NativeSyncProfile::presence+i)%kChannelSequenceSlots))))continue;
       expected=i*NativeSyncProfile::periodUs-(estimate-creditWindow.boundary)+16*1024;
       ++openings;
      }
      assert(openings==2 && waitUs==expected);
      auto incompatible=std::make_unique<SharedNativeDiscovery>(test);
      auto &channelTable=peerTableFind(incompatible->peers,reply)->channels;
      channelTable.encoding=3;
      for(unsigned i=0;i<channelTable.count;++i)
       if(channelTable.entries[i].channel==test.radioChannel)channelTable.entries[i].auxiliary=131;
      assert(!peerPrimaryCompatible(test.radioChannel,131));
      assert(incompatible->uploadCreditWaitUs(reply,at)==16*1024);
      auto stale=test;stale.epochHostNs=0;assert(stale.uploadCreditWaitUs(reply,at)==16*1024);
      auto rx=test;
      auto feedback=small;--feedback.bytes[55];
      memcpy(feedback.bytes+22,reply+22,32);
      assert(test.uploadWindowPacket(feedback,at));
      auto orderedCopy=std::make_unique<NativeDiscoverySession>(d);auto &ordered=*orderedCopy;assert(ordered.offer(feedback.bytes,feedback.length,at) && ordered.offer(reply,quicReply.length,at));
      unsigned front=99;assert(test.selectWindow(test.startedWindow,ordered,clock,at,42,0,front)==0 && front==0);
      ++feedback.bytes[55];assert(!test.uploadWindowPacket(feedback,at));--feedback.bytes[55];
      auto &inbound=rx.transferFlows[rx.transferFlowIndex];inbound.uploadAckBytes=0;
      assert(!rx.receiveFeedback(feedback,at)); // Last bulk reception was on another channel.
      rx.noteTransferPacket(udp,sizeof(udp),true,at);
      assert(rx.receiveFeedback(feedback,at));
      auto feedbackQueueCopy=std::make_unique<NativeDiscoverySession>(d);auto &feedbackQueue=*feedbackQueueCopy;assert(feedbackQueue.offer(feedback.bytes,feedback.length,at));
      unsigned index=0;
      assert(rx.selectWindow(rx.requestWindow,feedbackQueue,clock,at,0,0,index)==0);
      assert(rx.selectWindow(rx.startedWindow,feedbackQueue,clock,at,42,0,index)==0);
      auto mixedRxCopy=std::make_unique<NativeDiscoverySession>(d);auto &mixedRx=*mixedRxCopy;
      assert(mixedRx.offer(otherFlow.bytes,otherFlow.length,at) && mixedRx.offer(feedback.bytes,feedback.length,at));
      assert(rx.selectWindow(rx.startedWindow,mixedRx,clock,at,42,0,index)==0 && index==1);
      rx.preferWideDiscovery=true;inbound.wideRxBytes=rx.BulkTransferBytes;
      assert(rx.receiveWindowRemaining(feedbackQueue,clock,at)==left);
      assert(rx.receiveWindowRemaining(feedbackQueue,clock,at,&feedback)==left);
      auto &rxPeer=rx.peers.peers[1];
      PeerMulticastWindow rxVisit;rxVisit.consider(rxPeer,clock,true,165,false,true);
      assert(rxVisit.peer);
      for(unsigned j=0;j<rxPeer.channels.count;++j){
       if(rxPeer.channels.entries[j].channel!=165)continue;
       auto &aux=rxPeer.channels.entries[j].auxiliary;const auto saved=aux;aux=81;
       const auto available=rx.receiveWindowRemaining(feedbackQueue,clock,at);
       assert((available>0)==(j!=rxVisit.slot));
       assert(rx.receiveWindowRemaining(feedbackQueue,clock,at,&feedback)==available);
       aux=saved;
      }
      rx.claimedTx=feedback;rx.dataPrepared=true;
      assert(encodeData(feedback.bytes,feedback.length,local,0,0,rx.frame,sizeof(rx.frame),rx.frameBytes)==DataError::Ok);
      assert(rx.dataWindowCurrent(clock,at,&left));
      assert(!rx.receiveFeedback(small,at) && !rx.receiveFeedback(quicReply,at));
      feedback.softwareRetries=1;assert(!rx.receiveFeedback(feedback,at));
      feedbackQueue.tx[feedbackQueue.txHead].softwareRetries=1;
      assert(rx.receiveFeedback(feedback,at,true));
      assert(rx.bulkTxVisitFits(feedbackQueue,0,clock,at)==(left>=ItlP2p::ListenerTimeEvent::BulkTxTu*1024));
      rx.claimedTx=feedback;assert(rx.dataWindowCurrent(clock,at,&left));
      feedback.softwareRetries=0;
      feedback.bytes[62]|=0x80;assert(!rx.receiveFeedback(feedback,at));feedback.bytes[62]&=0x7f;
      auto later=at+1048576000ULL;
      rx.noteTransferPacket(reply,quicReply.length,false,later);
      assert(!rx.receiveFeedback(feedback,later));
      unsigned selected=0;
      assert(test.selectWindow(test.startedWindow,pending,clock,at,42,0,selected)==0);
      assert(test.startedWindow.windowPeer && !test.startedWindow.localOpen);
      assert(test.dataVisitDelay(reply,clock,at,0)==test.NoVisit);
      assert(test.dataVisitDelay(reply,clock,at,0,&left,nullptr,false,nullptr,true)==0 && left>2000);
      const auto advertised=test.advertisedSlots;
      test.advertisedSlots=0;
      assert(test.dataVisitDelay(reply,clock,at,0,&left,nullptr,false,nullptr,true)==test.NoVisit);
      test.advertisedSlots=advertised;
      assert(test.uploadBaVisitDelay(pending,reply,clock,at,&left)==0 && left>2000);
      auto noUpload=std::make_unique<SharedNativeDiscovery>(test);
      noUpload->transferFlows[noUpload->transferFlowIndex].uploadAckBytes=0;
      assert(noUpload->uploadBaVisitDelay(pending,reply,clock,at)==test.NoVisit);
      test.claimedTx=quicReply;test.dataPrepared=true;
      assert(encodeData(reply,quicReply.length,local,0,0,test.frame,sizeof(test.frame),test.frameBytes)==DataError::Ok);
      assert(test.dataWindowCurrent(clock,at,&left) && left>2000);
      auto &flow=test.transferFlows[test.transferFlowIndex];++flow.ports;
      assert(!test.dataWindowCurrent(clock,at,&left));--flow.ports;
      auto &schedule=test.peers.peers[1].channels;
      PeerMulticastWindow current;current.consider(test.peers.peers[1],clock,true,165,false,true);
      assert(current.peer && schedule.entries[current.slot].channel==165);
      // A changed table can carry this flow only on a separately corroborated slot.
      auto &peer=test.peers.peers[1];const auto savedTiming=peer.timing;
      peer.timing.consistent=false;peer.timing.streak=1;peer.timing.receivedGp2=peer.syncReceivedGp2;
      peer.timing.stableSlots=0xffff;uint32_t stableLeft=0;
      assert(test.dataWindowCurrent(clock,at,&stableLeft) && stableLeft>2000 && stableLeft<=left);
      assert(test.dataVisitDelay(reply,clock,at,0)==test.NoVisit);
      PeerMulticastWindow group;group.consider(peer,clock,false,165,true,false,false,0xffff,true);
      assert(!group.peer);
      peer.timing.stableSlots&=~(1u<<current.slot);
      assert(!test.dataWindowCurrent(clock,at));
      peer.timing=savedTiming;
      auto &aux=schedule.entries[current.slot].auxiliary;
      const auto saved=aux;aux=81;assert(!test.dataWindowCurrent(clock,at,&left));aux=saved;
      bool mixedClass=false;
      for(unsigned j=0;j<schedule.count;++j){
       if(j==current.slot || schedule.entries[j].channel!=165)continue;
       auto &other=schedule.entries[j].auxiliary;const auto previous=other;other=81;
       uint32_t mixedLeft=0;
       assert(test.dataWindowCurrent(clock,at,&mixedLeft) && mixedLeft<=left && mixedLeft>2000);
       if(j==(current.slot+1)%schedule.count)assert(mixedLeft<left);
       other=previous;mixedClass=true;
      }
      assert(mixedClass);
      auto sparseClasses=test.peers.peers[1];
      for(unsigned j=0;j<16;++j)sparseClasses.channels.entries[j]={165,uint8_t(j<2?125:131)};
      const auto allowed=test.compatibleSlotMask(sparseClasses.channels,165);
      assert(allowed==3);
      bool idleOpen=false;
      for(unsigned step=0;step<1048576;step+=1024){
       PeerMulticastWindow usable,unfiltered;
       usable.consider(sparseClasses,gp2+step,true,165,false,false,true,allowed);
       unfiltered.consider(sparseClasses,gp2+step,true,165,false,false,true);
       assert(!unfiltered.peer);
       if(usable.peer){assert(usable.slot<2);idleOpen=true;break;}
      }
      assert(idleOpen);
      test.advertisedSlots=0;assert(!test.dataWindowCurrent(clock,at,&left));test.advertisedSlots=0x0707;
     }
     assert(test.dataVisitDelay(reply,clock,at,1,nullptr,&quicReply)==0);
     quicReply.softwareRetries=1;
     assert(test.dataVisitDelay(reply,clock,at,0,nullptr,&quicReply)==0);
     quicReply.softwareRetries=0;
     assert(test.dataVisitDelay(small.bytes,clock,at,0,nullptr,&small)==test.NoVisit);
    }
    assert(reused && away && lookahead);
    assert(!test.dataClockCurrent(gp2,test.endNs+1));
    auto noProof=test;
    noProof.transferFlows[noProof.transferFlowIndex].uploadAckBytes=0;
    unsigned crossing=0;
    for(unsigned us=0;us<1048576;us+=1024){
     const auto at=now+uint64_t(us)*1000;
     const auto clock=gp2+us;
     uint32_t localLeft=0,peerLeft=0;
     if(test.advertisedDelay(clock,&localLeft))continue;
     if(test.dataVisitDelay(reply,clock,at,0,&peerLeft,&quicReply) || peerLeft<=localLeft)continue;
     ++crossing;
     assert(noProof.dataVisitDelay(reply,clock,at,0,&peerLeft,&quicReply)==0 && peerLeft<=localLeft);
    }
    assert(crossing);
   }
   {
    auto aligned=native;
    auto &f=aligned.transferFlows[aligned.transferFlowIndex];f.uploadAckBytes=aligned.BulkTransferBytes;
    aligned.receiveServiceAtNs=0; // Upload in isolation, then inject competing receive work below.
    aligned.schedule.nextPsf=now+2000000000ULL;
    pending.mifService.sent=1;
    unsigned zeroLead=0,shifted=0,extraGrants=0,shiftedBeyondShortGrant=0,closerOpenings=0;
    for(unsigned us=0;us<1048576;us+=512){
     const auto at=now+uint64_t(us)*1000;
     aligned.schedule.nextMif=at;
     uint32_t remaining=0;
     if(!aligned.dataVisitDelay(reply,gp2+us,at,0,&remaining,&quicReply) &&
        remaining>=32768 && remaining<49152 && aligned.bulkTxVisitFits(pending,0,gp2+us,at))++extraGrants;
     if(aligned.uploadControlDelayUs(pending,at,0))++zeroLead;
     const auto shift=aligned.uploadControlDelayUs(pending,at,4000);
     if(!shift)continue;
     if(!shifted){
      auto mixed=std::make_unique<NativeDiscoverySession>(pending);
      ++mixed->tx[mixed->txHead].bytes[55];
      assert(aligned.uploadControlDelayUs(*mixed,at,4000)==shift);
     }
     ++shifted;
     assert(shift<=12384);
     using Control=ItlAwdl::BoundedControlSchedule;
     aligned.schedule.nextPsf=at;aligned.schedule.nextMif=now+2000000000ULL;
     assert(!aligned.uploadControlDelayUs(pending,at,4000,Control::Psf));
     aligned.schedule.psf=1;
     assert(aligned.uploadControlDelayUs(pending,at,4000,Control::Psf)==shift);
     assert(!aligned.uploadControlDelayUs(pending,at+12384000,4000,Control::Psf));
     aligned.schedule.nextMif=at;
     assert(!aligned.uploadControlDelayUs(pending,at,4000,Control::Psf));
     aligned.schedule.psf=0;aligned.schedule.nextPsf=now+2000000000ULL;
     if(aligned.dataVisitDelay(reply,gp2+us+4000+shift,at+uint64_t(4000+shift)*1000,
                               ItlP2p::ListenerTimeEvent::GuardUs/2,nullptr,&quicReply)
        <=ItlP2p::ListenerTimeEvent::GuardUs/2)++closerOpenings;
     if(shift>16384-12384/2){
      ++shiftedBeyondShortGrant;
      aligned.schedule.nextPsf=at+uint64_t(shift)*1000;
      const auto earlier=aligned.uploadControlDelayUs(pending,at,4000);
      assert(earlier<shift);
      aligned.schedule.nextPsf=now+2000000000ULL;
     }
     assert(!aligned.uploadControlDelayUs(pending,at+uint64_t(shift)*1000,4000));
     pending.mifService.sent=0;assert(!aligned.uploadControlDelayUs(pending,at,4000));pending.mifService.sent=1;
     aligned.receiveServiceAtNs=at;assert(!aligned.uploadControlDelayUs(pending,at,4000));aligned.receiveServiceAtNs=0;
    }
    assert(zeroLead);printf("upload phase sweep 2048 positions: PSF=%u, zero-lead MIF=%u, within 2ms=%u\n",shifted,zeroLead,closerOpenings);
    assert(shifted && extraGrants && shiftedBeyondShortGrant && closerOpenings);
    unsigned extendedPlans=0;
    for(unsigned us=0;us<1048576;us+=512){
     const auto at=now+uint64_t(us)*1000;const auto clock=gp2+us;
     bool extended=false;
     if(!aligned.controlBulkVisitFits(pending,clock,at,4000,&extended) || !extended)continue;
     ++extendedPlans;
     const auto delay=aligned.dataVisitDelay(reply,clock+4000,at+4000000,22768,nullptr,&quicReply);
     assert(delay>16384 && delay<=22768);
     assert(!aligned.bulkTxVisitFits(pending,0,clock,at,4000,true));
     aligned.receiveServiceAtNs=at;
     bool conflict=false;aligned.controlBulkVisitFits(pending,clock,at,4000,&conflict);
     assert(!conflict);aligned.receiveServiceAtNs=0;
    }
    assert(extendedPlans);printf("extended control openings: %u\n",extendedPlans);
    bool sharedGrant=false;
    for(unsigned us=0;us<1048576;us+=1024){
     const auto at=now+uint64_t(us)*1000;const auto clock=gp2+us;
     if(aligned.dataVisitDelay(reply,clock,at,0,nullptr,&quicReply)==0)continue;
     if(!aligned.bulkTxVisitFits(pending,0,clock,at,0,true))continue;
     assert(!aligned.bulkTxVisitFits(pending,0,clock,at));
     auto mixedCopy=std::make_unique<NativeDiscoverySession>(pending);auto &mixed=*mixedCopy;++mixed.tx[mixed.txHead].bytes[55];
     assert(!aligned.bulkTxVisitFits(mixed,0,clock,at,0,true));
     assert(aligned.controlBulkVisitFits(mixed,clock,at,0));
     mixed.tx[mixed.txHead]=pending.tx[pending.txHead];
     auto &shortHead=mixed.tx[mixed.txHead];
     shortHead.length=86;shortHead.bytes[18]=shortHead.bytes[58]=0;shortHead.bytes[19]=shortHead.bytes[59]=32;
     assert(aligned.bulkTxVisitFits(mixed,0,clock,at,0,true));
     ++mixed.tx[(mixed.txHead+1)%mixed.QueueCapacity].bytes[55];
     assert(!aligned.bulkTxVisitFits(mixed,0,clock,at,0,true));
     assert(mixed.offer(shortHead.bytes,shortHead.length,at));
     assert(!aligned.bulkTxVisitFits(mixed,0,clock,at,0,true));
     assert(mixed.offer(reply,quicReply.length,at));
     assert(aligned.bulkTxVisitFits(mixed,0,clock,at,0,true));
     uint32_t remaining=0;
     const auto delay=aligned.dataVisitDelay(reply,clock,at,16384,&remaining,&quicReply);
     assert(delay && delay<=16384 && remaining>=32768-delay);
     assert(aligned.dataVisitDelay(reply,clock+delay,at+uint64_t(delay)*1000,0,nullptr,&quicReply)==0);
     f.uploadAckBytes=0;assert(!aligned.bulkTxVisitFits(pending,0,clock,at,0,true));
     sharedGrant=true;break;
    }
    assert(sharedGrant);
   }
   auto cooled=native;
   cooled.bulkStartRefused(now);
   assert(cooled.bulkStartRefusals==1 && cooled.bulkRetryNs==now+SharedNativeDiscovery::UploadFeedback::CycleNs);
   for(unsigned us=0;us<1048576;us+=1024){
    const auto at=now+uint64_t(us)*1000;
    if(!native.bulkTxVisitFits(pending,0,gp2+us,at))continue;
    assert(!cooled.bulkTxVisitFits(pending,0,gp2+us,at));
    cooled.bulkRetryNs=at;assert(cooled.bulkTxVisitFits(pending,0,gp2+us,at));break;
   }
   auto upload=native;
   upload.transferFlows[upload.transferFlowIndex].uploadAckBytes=upload.BulkTransferBytes;
   upload.bulkStartRefused(now);
   const uint64_t oneSlot=uint64_t(NativeSyncProfile::periodUs)*1000;
   assert(upload.uploadBulkRetryNs==now+oneSlot);
   bool retried=false;
   for(unsigned us=0;us<1048576;us+=1024){
    const auto at=now+uint64_t(us)*1000;
    if(!native.bulkTxVisitFits(pending,0,gp2+us,at))continue;
    if(at<now+oneSlot){assert(!upload.bulkTxVisitFits(pending,0,gp2+us,at));continue;}
    assert(upload.bulkTxVisitFits(pending,0,gp2+us,at));
    auto recovered=upload;
    const auto deadline=recovered.bulkRetryNs;
    recovered.bulkUploadAcked(16,at);
    recovered.bulkUploadAcked(32,now);
    assert(recovered.uploadBulkRetryNs==now+oneSlot);
    recovered.bulkUploadAcked(32,at);
    assert(!recovered.uploadBulkRetryNs && recovered.bulkRetryNs==deadline && recovered.uploadCooldownResets==1);
    recovered.bulkStartRefused(at);
    assert(recovered.uploadBulkRetryNs==at+oneSlot);
    upload.bulkStartRefused(at);
    assert(upload.uploadBulkRetryNs==at+SharedNativeDiscovery::UploadFeedback::CycleNs);
    assert(!upload.bulkTxVisitFits(pending,0,gp2+us,at));
    retried=true;break;
   }
   assert(retried);
   native.dataPrepared=true;native.claimedTx=quicReply;
   pending.wifiSequence=pending.awdlSequence=4095;
   auto &otherHead=pending.tx[pending.txHead];
   otherHead.bytes[5]^=0x80; // Unregistered destination stays at the queue head.
   PairReplay rt{native,pending};PairReplay::ItlSharedManagementTx first{&rt};
   assert(encodeData(reply,quicReply.length,native.local,4095,4095,first.buffer.storage,sizeof(first.buffer.storage),first.buffer.length)==DataError::Ok);
   unsigned clock=0;while(clock<1048576 && native.dataVisitDelay(reply,gp2+clock,now+uint64_t(clock)*1000,0)!=0)clock+=1024;
   assert(clock<1048576);rt.now=now+uint64_t(clock)*1000;
   auto &bulk=pending.tx[(pending.txHead+1)%pending.QueueCapacity];
   bulk.softwareRetries=1;rt.tryNativeFollower(first,local);assert(!first.pair && pending.txCount==2);bulk.softwareRetries=0;
   bulk.bytes[62]|=0x80;rt.tryNativeFollower(first,local);assert(!first.pair && pending.txCount==2);bulk.bytes[62]&=0x7f;
   rt.admit=false;rt.tryNativeFollower(first,local);assert(!first.pair && pending.txCount==2);
   rt.admit=true;rt.tryNativeFollower(first,local);
   assert(first.pair && pending.txCount==1 && pending.tx[pending.txHead].bytes[5]!=reply[5]);
   assert(first.pair->packets[0].bytes[5]==reply[5]);delete first.pair;
  }
  {
   auto sessionCopy=std::make_unique<NativeDiscoverySession>(d);auto &session=*sessionCopy;
   auto native=n;PairReplay rt{native,session};rt.now=now;
   native.systemManaged=native.dataPrepared=true;session.sharedBsd=true;
   session.awdlSequence=session.wifiSequence=4095;
   native.claimedTx=quicReply;native.claimedTx.bytes[90]^=1;
   PairReplay::ItlSharedManagementTx first{&rt};
   assert(encodeData(native.claimedTx.bytes,native.claimedTx.length,native.local,4095,4095,
          first.buffer.storage,sizeof(first.buffer.storage),first.buffer.length)==DataError::Ok);
   assert(session.offer(reply,quicReply.length,now) && session.txCount==1);
   auto &next=session.tx[session.txHead];
   next.softwareRetries=1;rt.tryNativeFollower(first,local);assert(!first.pair);next.softwareRetries=0;
   ++next.bytes[38];rt.tryNativeFollower(first,local);assert(!first.pair);--next.bytes[38];
   rt.admit=false;rt.tryNativeFollower(first,local);assert(!first.pair && session.txCount==1 && session.wifiSequence==4095);
   assert(!memcmp(native.frame,first.buffer.storage,first.buffer.length));
   first.queueId=19;
   while(session.txCount<63)assert(session.offer(reply,quicReply.length,now));
   auto baseline=std::make_unique<NativeDiscoverySession>(session);
   {
    auto &ba=rt.awdlListenerContextTrace.peerLane.txBa;ba.window=64;ba.finishSupply(16,6,false);
    rt.admit=true;rt.stopAt=64;rt.doors=0;rt.tryNativeFollower(first,local);
    assert(first.pair && first.pair->count==10);
    first.pair->retiredPrefix=6;rt.tryNativeFollower(first,local);
    assert(first.pair->count==16 && session.txCount==48);
    delete first.pair;first.pair=nullptr;rt.awdlListenerContextTrace.peerLane={};
   }
   struct Case {unsigned window,stop,expected;bool memory;};
   const Case cases[]={{64,64,32,true},{2,8,2,true},{4,8,4,true},{5,8,5,true},{64,16,16,true},{9,16,9,true},{64,8,8,true},{64,12,12,true},
                       {64,4,4,true},{64,5,5,true},{64,6,6,true},{64,7,7,true},{64,8,4,false}};
   for(const auto &c:cases){
    session=*baseline;rt.admit=true;rt.doors=0;rt.stopAt=c.stop;rt.refillMemory=c.memory;
    auto &lane=rt.awdlListenerContextTrace.peerLane;lane.txBa.window=c.window;
    lane.txBaRefillFrames=lane.txBaRefillVisits=lane.txBaRefillWindowRefusals=0;
    rt.tryNativeFollower(first,local);
    assert(first.pair && first.pair->count==c.expected && session.txCount==64-c.expected);
    assert(session.pairedTxPending==c.expected-1 && lane.txBaRefillFrames==(c.expected>4?c.expected-4:0));
    assert(rt.doors==(c.window>4?1+c.expected-4:0) && first.pair->notifiedCount==(rt.doors?c.expected:0u));
    assert(lane.txBaRefillVisits==(c.window>4) && lane.txBaRefillWindowRefusals==(c.memory && c.stop<c.window && c.stop<32));
    assert(session.wifiSequence==c.expected-2 && session.awdlSequence==c.expected-2);
    assert(first.pair->packet(c.expected-1).bytes[90]==reply[90]);
    assert(native.claimedTx.bytes[90]!=reply[90] && !memcmp(native.frame,first.buffer.storage,first.buffer.length));
    if(c.expected==32){
     first.pair->retiredPrefix=16;
     rt.tryNativeFollower(first,local);
     assert(first.pair->count==48 && session.txCount==16 && lane.txBaLiveRefills==16);
     first.pair->retiredPrefix=40;
     rt.tryNativeFollower(first,local);
     assert(first.pair->count==64 && !session.txCount && session.pairedTxPending==63);
     assert(lane.txBaLiveRefills==32 && lane.txBaBeyond16==1 && lane.txBaBeyond32==1);
     assert(first.evidence.maxRetireAdvance==64 && first.pair->member(first,63).olderCount==62);
    }
    delete first.pair;first.pair=nullptr;
   }
  }
  {
   auto fullCopy=std::make_unique<NativeDiscoverySession>(d);auto &full=*fullCopy;full.pairedTxPending=true;
   while(full.txCount<full.MaxQueued-1)assert(full.offer(reply,quicReply.length,now));
   assert(!full.offer(reply,quicReply.length,now));
   for(unsigned j=0;j<2;++j)assert(full.retryFront(reply,quicReply.length,0,0,now,now));
   assert(full.txCount==full.MaxQueued+1 && !full.offer(reply,quicReply.length,now));
  }
  uint8_t earlierTcp[74]={};
  memcpy(earlierTcp,reply,54);
  earlierTcp[18]=0;earlierTcp[19]=20;earlierTcp[20]=6;
  earlierTcp[54]=0x22;earlierTcp[55]=0x42;earlierTcp[56]=0x80;earlierTcp[57]=1;
  earlierTcp[66]=0x50;earlierTcp[67]=0x10;
  assert(d.offer(earlierTcp,sizeof(earlierTcp),now));
  reply[62]=0xe0; // QUIC v1 Handshake on the known flow.
  assert(d.offer(reply,quicReply.length,now));
  assert(n.nextFlowPacket(d,0,now)==1);
  NativeDiscoverySession::Packet taken;
  assert(d.takeTx(now,taken)&&d.takeTx(now,taken));
  assert(d.offer(earlierTcp,sizeof(earlierTcp),now));
  reply[62]=0x40;assert(d.offer(reply,quicReply.length,now));
  reply[62]=0xe0;assert(d.offer(reply,quicReply.length,now));
  assert(n.nextFlowPacket(d,0,now)==1); // Advance the earlier 1-RTT datagram before the same-flow handshake.
  assert(n.nextFlowPacket(d,1,now)==1);
  while(d.takeTx(now,taken)){}

  // A competing 8770 SYN yields one turn to the confirmed outgoing flow
  // after a TCP submission. A UDP submission clears lastTcpFlow at runtime.
  {
   const auto prior=n.transferChannelTrial;
   earlierTcp[67]=2;reply[62]=0x40;
   assert(d.offer(earlierTcp,sizeof(earlierTcp),now));
   assert(d.offer(reply,quicReply.length,now));
   const int peer=d.peerIndex(reply);assert(peer>=0);
   n.transferChannelTrial={};
   n.transferChannelTrial.sample(6,n.quicPorts(reply,false),true,true,1200,now);
   assert(n.nextFlowPacket(d,0,now)==0);
   n.lastTcpFlow[peer]=n.tcpFlow(d.tx[d.txHead]);
   assert(n.nextFlowPacket(d,0,now)==1);
   ++n.transferChannelTrial.ports;
   assert(n.nextFlowPacket(d,0,now)==0);
   n.lastTcpFlow[peer]=0;n.transferChannelTrial=prior;earlierTcp[67]=0x10;
   while(d.takeTx(now,taken)){}
  }

  using ChannelTrial=SharedNativeDiscovery::TransferChannelTrial;
  {
   ChannelTrial t;t.sample(6,1,true,true,1200,now);
   t.evaluate(6,now+ChannelTrial::CycleNs);
   const auto moved=now+ChannelTrial::CycleNs;
   t.moved(157,moved);auto silent=t;
   silent.evaluate(157,moved+2*ChannelTrial::CycleNs);
   assert(silent.phase==ChannelTrial::Keep6 && !silent.sampleStartNs);
   silent.moved(6,moved+2*ChannelTrial::CycleNs);
   assert(silent.phase==ChannelTrial::Keep6);
   auto interrupted=t;
   interrupted.moved(6,moved+1);
   assert(interrupted.phase==ChannelTrial::Baseline && interrupted.bytes6==0);
   const auto first=moved+ChannelTrial::CycleNs*3/2;
   t.sample(149,1,true,true,1200,first);
   assert(!t.sampleStartNs);
   t.sample(157,1,true,true,1200,first);
   t.evaluate(157,moved+2*ChannelTrial::CycleNs);
   assert(t.phase==ChannelTrial::Measuring);
   t.sample(157,1,true,true,1200,first+ChannelTrial::CycleNs-1);
   t.evaluate(157,first+ChannelTrial::CycleNs);
   assert(t.phase==ChannelTrial::KeepAlternate && t.alternateBytes==2400);
  }
  const auto savedTrial=n.transferChannelTrial;
  const auto savedChannels=other.channels;
  // The C125u iPhone advertised nine windows on 6 and seven on 149.
  for(unsigned i=0;i<other.channels.count;++i)
   other.channels.entries[i]=entry((0xfbc0u&(1u<<i))?6:149);
  auto &trial=n.transferChannelTrial;
  trial={};
  trial.sample(6,1,false,false,4000,now);
  assert(n.selectTransferChannel(d,gp2,now)==6);
  assert(n.retuneTransferChannel(d,gp2,now)==6);
  const auto movedAt=now+ChannelTrial::CycleNs;
  assert(n.retuneTransferChannel(d,gp2,movedAt)==149);
  trial.outbound=true;
  assert(n.retuneTransferChannel(d,gp2,movedAt)==6 && trial.phase==ChannelTrial::Ready);
  {
   auto early=trial;early.quic=true;
   auto busyCycle=[&](ChannelTrial &t,uint32_t pair,uint64_t at){
    t.sample(6,1,true,true,16384,at);
    for(unsigned i=0;i<4;++i)t.uploadActivity(6,pair,false,36,at);
   };
   auto sparse=early;
   for(unsigned cycle=0;cycle<3;++cycle){
    const auto at=now+cycle*ChannelTrial::CycleNs;
    sparse.sample(6,1,true,true,16384,at);
    for(unsigned i=0;i<3;++i)sparse.uploadActivity(6,1,false,512,at);
   }
   assert(!sparse.earlyUpload && !sparse.uploadBaseline);
   busyCycle(early,2,now);
   busyCycle(early,1,now+ChannelTrial::CycleNs);
   assert(!early.earlyUpload && !early.uploadBaseline);
   auto gap=early;
   busyCycle(gap,1,now+3*ChannelTrial::CycleNs);
   assert(!gap.earlyUpload);
   busyCycle(early,1,now+2*ChannelTrial::CycleNs);
   assert(early.earlyUpload && !early.uploadBaseline);
   early.sample(6,1,true,true,1200,now+2*ChannelTrial::CycleNs+1);
   assert(early.uploadBaseline && early.bytes6==1200 && early.phase==ChannelTrial::Baseline);
   auto warmed=trial;
   const auto edge=warmed.sinceNs+ChannelTrial::UploadWarmupNs;
   warmed.sample(6,1,false,true,1000,edge-1);
   warmed.sample(6,2,false,true,1000,edge);
   assert(!warmed.uploadBaseline);
   warmed.sample(6,1,false,true,1200,edge);
   assert(warmed.uploadBaseline && warmed.phase==ChannelTrial::Baseline && warmed.bytes6==1200);
   warmed.evaluate(6,edge+ChannelTrial::CycleNs);
   assert(warmed.phase==ChannelTrial::Ready);
   const auto original=trial;trial=warmed;
   assert(n.retuneTransferChannel(d,gp2,movedAt)==6); // 6 has more visits here.
   for(unsigned i=0;i<other.channels.count;++i)other.channels.entries[i]=entry(i==8?6:149);
   assert(n.retuneTransferChannel(d,gp2,movedAt)==149);
   for(unsigned i=0;i<other.channels.count;++i)other.channels.entries[i]=entry((0xfbc0u&(1u<<i))?6:149);
   trial=original;
  }
  trial.outbound=false;
  assert(n.retuneTransferChannel(d,gp2,movedAt)==149);
  trial.moved(149,movedAt);
  const auto measuredAt=movedAt+ChannelTrial::CycleNs;
  trial.sample(149,1,false,false,2000,movedAt); // First eligible packet starts the measurement.
  trial.sample(149,2,false,false,9000,measuredAt); // Different connection.
  trial.sample(149,1,false,true,9000,measuredAt); // Different direction.
  trial.sample(149,1,false,false,2000,measuredAt);
  n.radioChannel=149;
  assert(n.retuneTransferChannel(d,gp2,measuredAt+ChannelTrial::CycleNs)==6);
  assert(trial.phase==ChannelTrial::Keep6 && trial.alternateBytes==2000);
  n.radioChannel=6;
  assert(n.retuneTransferChannel(d,gp2,measuredAt+ChannelTrial::CycleNs)==6);
  trial={};
  reply[62]=0x40;
  for(unsigned i=0;i<10;++i)n.noteUploadAck(quicReply,now);
  trial.evaluate(6,movedAt);
  assert(trial.phase==ChannelTrial::Idle);
  ++reply[57];
  for(unsigned i=0;i<10;++i)n.noteUploadAck(quicReply,movedAt);
  --reply[57];
  assert(trial.phase==ChannelTrial::Idle);
  for(unsigned i=0;i<3;++i)n.noteUploadAck(quicReply,movedAt);
  assert(trial.phase==ChannelTrial::Idle);
  n.noteUploadAck(quicReply,movedAt);
  assert(n.uploadServiceAtNs==movedAt);
  assert(trial.outbound && trial.phase==ChannelTrial::Baseline && trial.bytes6==1200);
  {
   auto upload=n;
   uint8_t feedback[62+32];memcpy(feedback,udp,sizeof(feedback));
   feedback[18]=feedback[58]=0;feedback[19]=feedback[59]=40;feedback[62]=0x40;
   SharedFollowerWindow slots;
   slots.slots=0xf0f0;slots.boundary=0xffff0000u;
   const auto period=NativeSyncProfile::periodUs;
   assert(!slots.overlapUs(0x0707,slots.boundary));
   assert(slots.overlapUs(0x0707,slots.boundary+4*period)==6*period);
   assert(slots.overlapUs(0x1010,slots.boundary-period/2)==period);
   auto wide=upload;wide.preferWideDiscovery=wide.wide80=true;wide.radioChannel=149;
   auto &wideFlow=wide.transferFlows[wide.transferFlowIndex];
   assert(wideFlow.quic && !wideFlow.wideReady());
   {
    auto rx=wide;auto &f=rx.transferFlows[rx.transferFlowIndex];auto &check=f.comparison;
    for(unsigned i=0;i<20;++i)rx.noteTransferPacket(udp,sizeof(udp),true,movedAt);
    assert(f.wideRxBytes>=rx.BulkTransferBytes && check.start && !check.homeSample);
    auto bytes=check.bytes;rx.noteUploadAck(quicReply,movedAt);assert(check.bytes==bytes);
    auto shortReply=quicReply;shortReply.length=94;
    shortReply.bytes[18]=shortReply.bytes[58]=0;shortReply.bytes[19]=shortReply.bytes[59]=40;
    ++shortReply.bytes[57];
    for(unsigned i=0;i<4;++i)rx.noteUploadAck(shortReply,movedAt);
    assert(!f.homeCarriesTransfer(movedAt));
    --shortReply.bytes[57];
    for(unsigned i=0;i<4;++i)rx.noteUploadAck(shortReply,movedAt);
    assert(f.homeCarriesTransfer(movedAt) && check.bytes==bytes);
    auto trip=movedAt+check.Span;
    rx.noteTransferPacket(udp,sizeof(udp),true,trip);
    assert(check.homeSample && check.homeBytes==bytes);
    check.moved(149,157,trip);rx.radioChannel=157;
    rx.noteTransferPacket(udp,sizeof(udp),true,trip);
    rx.noteTransferPacket(udp,sizeof(udp),true,trip+check.Span);
    assert(check.trialBytes==1200 && check.slower.has(157));
   }
   for(unsigned cycle=0;cycle<2;++cycle){
    const auto at=movedAt+cycle*ChannelTrial::CycleNs;
    for(unsigned i=0;i<16;++i)wide.noteUploadAck(quicReply,at);
    assert(!wideFlow.wideReady());
    for(unsigned i=0;i<4;++i)wide.noteTransferPacket(feedback,sizeof(feedback),true,at);
   }
   assert(wide.wideTransferReady(measuredAt) && wideFlow.homeCarriesTransfer(measuredAt));
   {
    auto sparse=wide;auto &flow=sparse.transferFlows[sparse.transferFlowIndex];
    const auto at=measuredAt+flow.comparison.Span;
    // A live QUIC upload can get one return datagram while link completions keep advancing.
    flow.comparison.advance(149,at,0);
    for(unsigned i=0;i<16;++i)sparse.noteUploadAck(quicReply,at);
    assert(!flow.homeCarriesTransfer(at));
    sparse.noteTransferPacket(feedback,sizeof(feedback),true,at+1);
    assert(!flow.wideFeedback.recentlyBusy(at+1-flow.wideFirstAckNs));
    assert(flow.homeCarriesTransfer(at+1));
    assert(!flow.homeCarriesTransfer(at+1+flow.comparison.Span));
   }
   assert(!wide.wideTransferReady(measuredAt+wide.RetargetIntervalNs));
   wide.radioChannel=165;assert(wide.returningToDiscovery(149));
   assert(!wide.returningToDiscovery(157));
   wide.radioChannel=6;assert(!wide.returningToDiscovery(149));
   for(unsigned cycle=0;cycle<2;++cycle){
    const auto at=movedAt+cycle*ChannelTrial::CycleNs;
    upload.transferChannelTrial.evaluate(6,at);
    for(unsigned i=0;i<14;++i)upload.noteUploadAck(quicReply,at);
    for(unsigned i=0;i<32;++i)upload.noteTransferPacket(feedback,sizeof(feedback),true,at);
    assert(upload.transferChannelTrial.earlyUpload==(cycle==1));
   }
   upload.noteUploadAck(quicReply,measuredAt+1);
   assert(upload.transferChannelTrial.uploadBaseline && upload.transferChannelTrial.bytes6==1200);
   upload.radioChannel=149;upload.transferChannelTrial.moved(149,measuredAt+2);
   assert(upload.alternateLastRxNs==0);
   ++feedback[55];upload.noteTransferPacket(feedback,sizeof(feedback),true,measuredAt+3);--feedback[55];
   assert(upload.alternateLastRxNs==0);
   upload.noteTransferPacket(feedback,sizeof(feedback),true,measuredAt+4);
   assert(upload.alternateLastRxNs==measuredAt+4 && upload.transferChannelTrial.alternateBytes==0);

  }
  trial.evaluate(6,measuredAt);
  assert(trial.phase==ChannelTrial::Ready);
  trial.moved(149,measuredAt);
  const auto uploadMeasuredAt=measuredAt+ChannelTrial::CycleNs;
  trial.sample(149,trial.ports,true,false,9000,uploadMeasuredAt);
  assert(trial.alternateBytes==0);
  n.radioChannel=149;
  for(unsigned i=0;i<15;++i)n.noteUploadAck(quicReply,uploadMeasuredAt);
  assert(trial.alternateBytes==18000);
  trial.evaluate(149,uploadMeasuredAt+ChannelTrial::CycleNs);
  assert(trial.phase==ChannelTrial::KeepAlternate);
  const auto returned=uploadMeasuredAt+ChannelTrial::CycleNs;
  trial.moved(6,returned);
  assert(trial.phase==ChannelTrial::Baseline && trial.bytes6==0);
  trial.uploadBaseline=true; // Upload was already qualified before the excursion.
  trial.sample(6,trial.ports,true,true,1200,returned);
  trial.evaluate(6,returned+ChannelTrial::CycleNs);
  assert(trial.phase==ChannelTrial::Ready && trial.bytes6==1200);
  trial.moved(149,returned+ChannelTrial::CycleNs);
  assert(trial.phase==ChannelTrial::Measuring && !trial.alternateBytes);
  n.radioChannel=6;
  trial=savedTrial;
  other.channels=savedChannels;

  for(unsigned i=3;i<other.channels.count;++i)other.channels.entries[i]=entry(6);
  assert(n.retuneTransferChannel(d,gp2,now)==6); // Avoid a gratuitous move from the discovery channel.
  n.radioChannel=149;
  assert(n.selectTransferChannel(d,gp2,now)==6);
  assert(n.retuneTransferChannel(d,gp2,now)==149); // The active peer still visits our channel.
  other.timing.consistent=false;
  const uint64_t freshness=uint64_t(kPeerTimeoutUs)*1000;
  n.epochHostNs=now;n.epochGp2=gp2;
  assert(n.dataClockCurrent(gp2+100000,now+100000000));
  assert(n.retuneTransferChannel(d,gp2+100000,now+100000000)==149);
  assert(n.dataVisitDelay(other.address,gp2+100000,now+100000000,0)==n.NoVisit);
  assert(n.retuneTransferChannel(d,gp2+kPeerTimeoutUs,now+freshness)==6);
  constexpr uint64_t receiveOffset=100000000;
  udp[62]=0x40;
  n.noteTransferPacket(reply,quicReply.length,false,now+receiveOffset);
  assert(n.alternateLastRxNs==0); // Outgoing packets are not proof of a visit.
  ++udp[55];n.noteTransferPacket(udp,sizeof(udp),true,now+receiveOffset);--udp[55];
  assert(n.alternateLastRxNs==0); // Unknown flow cannot hold the channel.
  n.noteTransferPacket(udp,sizeof(udp),true,now+receiveOffset);
  assert(n.alternateLastRxNs==now+receiveOffset);
  assert(n.retuneTransferChannel(d,gp2+kPeerTimeoutUs,now+freshness)==149);
  assert(n.retuneTransferChannel(d,gp2+kPeerTimeoutUs+receiveOffset/1000,now+freshness+receiveOffset)==6);
  other.timing.consistent=true;other.channels=savedChannels;
  n.transferAtNs=now;
  assert(n.retuneTransferChannel(d,gp2,now)==149);
  assert(n.retuneTransferChannel(d,gp2,now+SharedNativeDiscovery::RetargetIntervalNs)==6);
  n.radioChannel=6;
  n.epochHostNs=n.epochGp2=0;
  memcpy(packet,local,6);memcpy(packet+6,peer.address,6);
  packet[54]=0x80;packet[55]=1;packet[56]=0x22;packet[57]=0x42;
  sendSegments(true,0,16);
  assert(n.selectTransferChannel(d,gp2,now)==149); // A second peer can't steal an active transfer.
  n.transferAtNs=0;
  sendSegments(true,0,16);
  assert(n.selectTransferChannel(d,gp2,now)==44);
  n.transferAtNs=0;
  packet[54]=0x22;packet[55]=0x42;packet[56]=0x80;packet[57]=1;
  sendSegments(true,0,16);
  assert(n.selectTransferChannel(d,gp2,now)==44);
  n.transferAtNs=0;
  n.peers.count=1;
  for(unsigned i=8;i<11;++i)peer.channels.entries[i]=entry(6);
  assert(n.selectPeerChannel(d,gp2,now)==6);
  n.systemManaged=false;peer.channels=oldChannels;
 }
 // A late native role can still schedule its first PSF after qualification.
 const uint64_t roleTime=c.endNs-kSelfControlHorizonNs+1;
 BoundedControlSchedule oldLease,newLease;
 assert(oldLease.arm(5,roleTime,c.endNs,64)&&newLease.arm(5,roleTime,n.endNs,64));
 assert(oldLease.due(5,roleTime,c.endNs-roleTime>=kSelfControlHorizonNs)==BoundedControlSchedule::None);
 assert(newLease.due(5,roleTime,n.endNs-roleTime>=kSelfControlHorizonNs)==BoundedControlSchedule::Psf);

 n.dataPrepared=true;n.frameBytes=80;memcpy(n.frame+4,remote,6);n.epochHostNs=n.startNs;n.epochGp2=42000;
 unsigned windows=0;
 for(uint32_t age=0;age<400000;age+=1000){const uint64_t now=n.startNs+uint64_t(age)*1000;
  if(!n.dataWindowCurrent(42000+age,now))continue;
  ++windows;assert(!n.dataWindowCurrent(42000+age,now+3000000));
  n.frame[9]^=4;assert(!n.dataWindowCurrent(42000+age,now));n.frame[9]^=4;
 }
 SharedFollowerWindow aligned;
 assert(n.follower(n.epochGp2,aligned));
 assert(windows&&n.dataWindowCurrent(n.epochGp2,n.startNs)&&!n.dataWindowCurrent(100000,n.endNs));
 const uint32_t nextBoundary=aligned.boundary+NativeSyncProfile::periodUs;
 assert(n.dataWindowCurrent(nextBoundary,n.startNs+uint64_t(nextBoundary-n.epochGp2)*1000));
 // C75 paired capture, native Mac Data + Infra Data. Replay an entire
 // cycle on each possible leased PHY, including wrap in the AW counter.
 {
  auto table=n.peers;auto &peer=table.peers[0];
  {
   auto candidates=table;candidates.count=2;candidates.peers[1]=peer;
   auto &other=candidates.peers[1];other.address[5]^=0x40;
   other.election.masterCounter++;
   SharedFollowerWindow selected;
   assert(selected.resolve(candidates,local,peer.syncReceivedGp2,6)&&peerSameAddress(selected.tree.syncAddress,other.address));
   assert(selected.resolve(candidates,local,peer.syncReceivedGp2,6,kElectionMetricInit,peer.address)&&peerSameAddress(selected.tree.syncAddress,peer.address));
   const auto savedPeers=n.peers;const bool managed=n.systemManaged;
   n.systemManaged=true;n.peers=candidates;memcpy(n.requestedParent,peer.address,6);
   assert(n.follower(peer.syncReceivedGp2,selected)&&peerSameAddress(selected.tree.syncAddress,peer.address));
   n.peers.peers[0].timing.consistent=false;
   assert(n.follower(peer.syncReceivedGp2,selected)&&peerSameAddress(selected.tree.syncAddress,other.address));
   n.peers=savedPeers;n.systemManaged=managed;memset(n.requestedParent,0,6);
   candidates.peers[0].timing.consistent=false;
   assert(!selected.resolve(candidates,local,peer.syncReceivedGp2,6,kElectionMetricInit,peer.address));
  }
  const uint8_t slots[]={149,149,149,149,36,36,36,36,6,6,149,6,36,36,36,36};
  for(unsigned i=0;i<16;++i)peer.channels.entries[i]=entry(slots[i]);
  peer.sync.nextAwSequence=0xffc0;peer.sync.txDownCounter=64;
  peer.timing.txDelayUs=0;peer.sync.masterChannel=149;
  {
   auto idle=std::make_unique<SharedNativeDiscovery>();
   idle->peers=table;idle->peers.count=1;idle->radioChannel=149;
   auto &target=idle->peers.peers[0];
   for(unsigned i=0;i<16;++i)target.channels.entries[i]=entry(i==0?149:6);
   const uint32_t clock=target.syncReceivedGp2;
   idle->advertisedAwZeroGp2=clock;idle->advertisedSlots=1;
   assert(idle->idleMifRequestUs(clock,27000,4000)==14384);
   // The phone advertised 149 in seven entries (0x0e0f); discovery can use those AWs too.
   for(unsigned i=0;i<16;++i)target.channels.entries[i]=entry((0x0e0f&(1u<<i))?149:6);
   assert(idle->idleMifRequestUs(clock,27000,4000)==14384);
   for(unsigned i=0;i<16;++i)target.channels.entries[i]=entry(i==0?149:6);
   auto &other=idle->peers.peers[1];other=target;other.address[5]^=1;
   other.syncReceivedGp2-=36000;
   for(unsigned i=0;i<16;++i)other.channels.entries[i]=entry(i==1?149:6);
   idle->peers.count=2;
   assert(idle->idleMifRequestUs(clock,27000,4000)==27000);
   idle->peers.count=1;
   assert(idle->idleMifRequestUs(clock,31000,4000)==31000); // Nominal TX within 4 ms of AW start.
   assert(idle->idleMifRequestUs(clock,27000,0)==27000);
   // With both choices outside local data slots, time the existing control TX to the peer.
   idle->advertisedSlots=2;
   assert(idle->advertisedDelay(clock+18384) && idle->idleMifRequestUs(clock,27000,4000)==14384);
   idle->peers.count=2;
   assert(idle->idleMifRequestUs(clock,27000,4000)==27000); // Another peer already has the nominal opening.
   idle->peers.count=1;
   idle->advertisedAwZeroGp2=clock+24000;
   idle->advertisedSlots=1;
   assert(idle->advertisedDelay(clock+18384) && !idle->advertisedDelay(clock+31000));
   assert(idle->idleMifRequestUs(clock,27000,4000)==27000); // Keep a nominal local window.
   idle->advertisedAwZeroGp2=clock;
   idle->advertisedSlots=0;
   assert(idle->idleMifRequestUs(clock,27000,4000)==27000);
   idle->advertisedSlots=1;
   assert(idle->idleMifRequestUs(clock+16*65536,27000,4000)==27000);
   uint8_t control[40]={0xd0};actionWrite32(control+32,clock);
   idle->systemManaged=true;ItlP2p::SharedManagementTx receipt={};receipt.submittedNs=123;
   assert(idle->recorded(control,sizeof(control),3,receipt));
   const auto &snapshot=idle->controlClocks[0];
   assert(snapshot.submittedNs==123 && snapshot.count==1);
   const auto &observed=snapshot.peers[0];
   assert(!memcmp(observed.address,target.address,6) && observed.syncGp2==clock && observed.slots==1);
   assert((clock-observed.zeroGp2)%(16*65536)==0);
   idle->radioChannel=36;
   assert(idle->recorded(control,sizeof(control),3,receipt) && snapshot.count==1 && !observed.slots);
   actionWrite32(control+32,clock-1);
   assert(idle->recorded(control,sizeof(control),3,receipt) && !snapshot.count);
   idle->radioChannel=149;
   target.timing.consistent=false;
   assert(idle->idleMifRequestUs(clock,27000,4000)==27000);
  }
  for(unsigned ch : {6u,149u}){
   for(unsigned i=0;i<16;++i){
    const uint32_t age=i*65536+8192,clock=peer.syncReceivedGp2+age;
    SharedFollowerWindow root;
    assert(root.resolve(table,local,clock,ch)&&root.common(root.aw)==(slots[i]==ch));
    assert(root.boundary==clock-8192&&root.aw==uint16_t(0xffc0+i*4));
    SelfControlInput input;memcpy(input.source,local,6);
    input.radioChannel=ch;input.follower=&root;input.generation=input.currentGeneration=5;
    input.epochGp2=peer.syncReceivedGp2;input.nowGp2=clock;
    input.epochHostNs=start;input.nowHostNs=start+uint64_t(age)*1000;
    input.leaseEndNs=start+4000000000ULL;
    uint8_t frame[600];size_t bytes=0;SelfControlEvidence proof;Advertisement decoded;
    assert(buildSelfControlAdvertisement(input,frame,sizeof(frame),bytes,proof));
    assert(decodeAdvertisement(frame,bytes,decoded)==AdvertisementResult::Valid);
    assert(!memcmp(decoded.sync.masterAddress,remote,6)&&decoded.election.height==1&&
           !memcmp(decoded.election.syncAddress,remote,6)&&decoded.sync.masterChannel==149);
    assert(decoded.sync.nextAwSequence==root.aw&&decoded.sync.txDownCounter==56);
    for(const auto &entry:decoded.channels.entries)assert(entry.channel==ch && entry.auxiliary==nativeOperatingClass(ch));
    input.wide80=true;
    if(ch==6){assert(!buildSelfControlAdvertisement(input,frame,sizeof(frame),bytes,proof));}
    else{
     assert(buildSelfControlAdvertisement(input,frame,sizeof(frame),bytes,proof));
     assert(decodeAdvertisement(frame,bytes,decoded)==AdvertisementResult::Valid);
     for(const auto &entry:decoded.channels.entries)assert(entry.channel==ch && entry.auxiliary==128);
     input.configuredMaster=6;
     assert(buildSelfControlAdvertisement(input,frame,sizeof(frame),bytes,proof));
     assert(decodeAdvertisement(frame,bytes,decoded)==AdvertisementResult::Valid && decoded.sync.masterChannel==149);
     input.follower=nullptr;
     assert(buildSelfControlAdvertisement(input,frame,sizeof(frame),bytes,proof));
     assert(decodeAdvertisement(frame,bytes,decoded)==AdvertisementResult::Valid);
     assert(decoded.sync.masterChannel==6 && decoded.sync.nextChannel==149);
     for(const auto &entry:decoded.channels.entries)assert(entry.channel==149 && entry.auxiliary==128);
    }
   }
  }
  const auto saved=n.peers;const uint32_t savedEpoch=n.epochGp2;
  n.peers=table;n.epochGp2=peer.syncReceivedGp2;
  for(unsigned ch : {6u,149u}){
   n.radioChannel=ch;
   for(unsigned i=0;i<16;++i){
    const uint64_t at=n.startNs+uint64_t(i*65536+8192)*1000;
    assert(n.receiveVisitDue(at,0)==(slots[i]==ch));
    assert(n.receiveVisitDue(at,65536)==(slots[i]==ch||slots[(i+1)%16]==ch));
   }
  }
  n.radioChannel=6;
  {
   // A second, published receiver is on ch6 in slot zero while the root is away.
   auto session=std::make_unique<NativeDiscoverySession>();auto &d=*session;
   auto &member=n.peers.peers[1];
   member=n.peers.peers[0];member.hasElection=false;member.address[5]=3;
   for(unsigned i=0;i<16;++i)member.channels.entries[i]=entry(i==0?6:149);
   n.peers.count=2;
   auto &published=d.peers[0];
   memcpy(published.key.mac,member.address,6);
   const uint8_t ip[]={0xfe,0x80,0,0,0,0,0,0,0,0,0,0xff,0xfe,0,0,3};
   memcpy(published.key.ip,ip,16);
   published.key.generation=n.ticket.generation;published.key.epoch=n.modelEpoch;
   published.published=true;
   constexpr uint32_t period=NativeSyncProfile::periodUs;
   const uint32_t gp2=n.epochGp2+8192;
   assert(n.backgroundScanDelay(d,gp2,2*period)==period-8192);
   member.syncReceivedGp2+=4096;
   assert(n.backgroundScanDelay(d,gp2,2*period)==period-8192+4096);
   for(unsigned i=0;i<16;++i)member.channels.entries[i]=entry(6);
   const uint32_t rootVisit=gp2+8*period;
   SharedFollowerWindow scanRoot;
   assert(n.follower(rootVisit,scanRoot)&&scanRoot.scanDelay(rootVisit,2*period)>0);
   assert(n.backgroundScanDelay(d,rootVisit,2*period)==scanRoot.scanDelay(rootVisit,2*period));
   member.timing.consistent=false;
   assert(n.backgroundScanDelay(d,gp2,2*period)==0);
   member.timing.consistent=true;published.key.epoch++;
   assert(n.backgroundScanDelay(d,gp2,2*period)==0);
   n.peers=table;
  }
  for(unsigned slot : {8u,9u,10u}){
   const uint32_t age=slot*NativeSyncProfile::periodUs;
   const uint32_t clock=n.epochGp2+age;
   const uint64_t now=n.startNs+uint64_t(age)*1000;
   const bool contiguous=slot==9;
   assert((n.dataVisitDelay(remote,clock,now,0)==0)==contiguous);
   assert(!n.localDataWindowCurrent(clock,now,false));
   assert(n.dataVisitDelay(remote,clock,now+3000000,0)==n.NoVisit);
  }
  {
   constexpr uint32_t period=NativeSyncProfile::periodUs;
   SelfControlEvidence proof;proof.nextBoundaryGp2=n.epochGp2+9*period;
   proof.currentAw=8*4+3;proof.availableSlots=1u<<8;
   n.controlAired(proof);
   const auto clock=n.epochGp2+9*period;const auto now=n.startNs+uint64_t(9*period)*1000;
   assert(!n.localDataWindowCurrent(clock,now,true));
   assert(n.dataVisitDelay(remote,clock,now,0)==n.NoVisit);
   uint32_t span=0;assert(n.advertisedDelay(clock-period+33,&span)==0&&span==period-33);
   assert(n.advertisedDelay(clock)==15*period);
   proof.availableSlots=1u<<9;n.controlAired(proof);
   assert(n.dataVisitDelay(remote,clock-32,now-32000,31)==n.NoVisit);
   assert(n.dataVisitDelay(remote,clock-32,now-32000,32)==32);
   proof.nextBoundaryGp2=100;proof.currentAw=65535;proof.availableSlots=0x8001;
   n.controlAired(proof);assert(!n.advertisedDelay(99,&span)&&span==period+1);
   uint32_t startGp2;uint16_t aw;
   n.advertisedWindow(99,startGp2,aw);assert(startGp2==100u-period && aw==65532);
   n.advertisedWindow(100,startGp2,aw);assert(startGp2==100 && aw==0);
   proof.currentAw=515;proof.nextBoundaryGp2=100+period;n.controlAired(proof);
   n.advertisedWindow(101,startGp2,aw);assert(startGp2==100 && aw==512);
   proof.availableSlots=0;n.controlAired(proof);assert(n.advertisedDelay(100)==n.NoVisit);
   n.advertisedSlots=0xffff;
  }
  // C94 native-Mac witness: only slot 8 is on channel 6. Its visit can
  // occur after 500 ms while the shared follower clock is still valid.
  for(unsigned i=0;i<16;++i)n.peers.peers[0].channels.entries[i]=entry(i==8?6:149);
  const uint8_t group[]={0x33,0x33,0,0,0,0xfb};
  const uint32_t sparseAge=8*65536+24*1024;
  const uint32_t sparseClock=n.epochGp2+sparseAge;
  const uint64_t sparseNow=n.startNs+uint64_t(sparseAge)*1000;
  SharedFollowerWindow sparseRoot;
  assert(n.follower(sparseClock,sparseRoot)&&sparseRoot.common(sparseRoot.aw));
  assert(n.dataVisitDelay(group,sparseClock,sparseNow,0)==0);
  PeerMulticastWindow betaGroup,sharedGroup,expiredGroup;
  betaGroup.consider(n.peers.peers[0],sparseClock);
  sharedGroup.consider(n.peers.peers[0],sparseClock,false,6,true);
  assert(!betaGroup.peer&&sharedGroup.peer&&sharedGroup.slot==8);
  expiredGroup.consider(n.peers.peers[0],n.epochGp2+1048576+sparseAge,false,6,true);
  assert(!expiredGroup.peer);
  const auto sparseSaved=n.peers.peers[0];
  n.peers.peers[0].timing.consistent=false;
  assert(n.dataVisitDelay(group,sparseClock,sparseNow,0)==n.NoVisit);
  n.peers.peers[0]=sparseSaved;
  assert(n.dataVisitDelay(group,sparseClock,sparseNow+3000000,0)==n.NoVisit);
  n.peers=saved;n.epochGp2=savedEpoch;n.radioChannel=6;
  SharedFollowerWindow invalid;
  assert(!invalid.resolve(table,local,peer.syncReceivedGp2+1048577,6));
  peer.sync.masterAddress[5]^=4;
  assert(!invalid.resolve(table,local,peer.syncReceivedGp2,6));
 }
 // Compare the planner to a microsecond-by-microsecond oracle using Beta's
 // unchanged admission result (not the planner's next-check arithmetic).
 for(unsigned multi=0;multi<2;++multi){
  auto &peer=n.peers.peers[0];auto original=peer.channels;
  for(unsigned i=0;i<peer.channels.count;++i)peer.channels.entries[i]=entry((i%3==0)?6:149);
  uint8_t group[]={0x33,0x33,0,0,0,0xfb};const auto *target=multi?group:remote;
  for(uint32_t age=0;age<490000;age+=23947){
   const auto horizon=128*1024u;uint32_t expected=n.NoVisit;
   PeerMulticastWindow initial;initial.consider(peer,n.epochGp2+age,!multi,6,multi!=0);
   for(uint32_t offset=0;offset<=horizon;++offset){
    const uint32_t t=age+offset,gp2=n.epochGp2+t;const uint64_t ns=n.startNs+uint64_t(t)*1000;
    PeerMulticastWindow visit;visit.consider(peer,gp2,!multi,6,multi!=0);
    uint64_t close=0;
    const bool admitted=visit.peer?n.localDataWindowCurrent(gp2,ns,!multi):
     multi&&!initial.hasSchedule&&!visit.hasSchedule&&NativeDiscoverySession::window(t,ns,n.endNs,close);
    if(admitted){expected=offset;break;}
   }
   assert(n.dataVisitDelay(target,n.epochGp2+age,n.startNs+uint64_t(age)*1000,horizon)==expected);
  }
  if(!multi){
   for(unsigned i=0;i<peer.channels.count;++i)peer.channels.entries[i]=entry((i==8 || i==9)?6:149);
   peer.channels.entries[9]=entry(149);
   unsigned sparseUs=0;
   for(uint32_t age=0;age<1048576;++age){
    PeerMulticastWindow visit;visit.consider(peer,peer.syncReceivedGp2+age,true);
    if(visit.peer){assert(visit.slot==8);++sparseUs;}
   }
   // The first or last visit can be clipped by synchronization freshness.
   assert(sparseUs>50000 && sparseUs<=65536-2*3072-2000);
   peer.channels.entries[9]=entry(6);
   // Recorded masks 0x300 and 0xb00: the adjacent pair gets one
   // guard per outer edge; the isolated third slot has its own edges.
   for(unsigned slots=2;slots<=3;++slots){
    if(slots==3)peer.channels.entries[11]=entry(6);
    unsigned usable=0;
    for(uint32_t age=0;age<1048576;age+=32){
     PeerMulticastWindow visit;visit.consider(peer,peer.syncReceivedGp2+age,true);
     if(visit.peer)usable+=32;
    }
    assert(usable>(slots==2?115000u:165000u) && usable<=slots*65536);
   }
   peer.channels.entries[11]=entry(149);
   // Five separated visits reproduce the bulk peer's C141 duty-cycle cliff.
   for(unsigned i=0;i<16;++i)peer.channels.entries[i]=entry(i<10 && i%2==0?6:149);
   unsigned regainedUs=0;
   for(uint32_t age=0;age<1048576;age+=128){
    PeerMulticastWindow idle,bulk,group,bulkGroup;
    const auto clock=peer.syncReceivedGp2+age;
    idle.consider(peer,clock,true);bulk.consider(peer,clock,true,6,false,true);
    group.consider(peer,clock,false,6,true);bulkGroup.consider(peer,clock,false,6,true,true);
    assert(group.peer==bulkGroup.peer && (!idle.peer || bulk.peer));
    if(!idle.peer && bulk.peer){assert(peer.channels.entries[bulk.slot].channel==6);regainedUs+=128;}
   }
   assert(regainedUs>100000);
   const auto oldTransfer=n.transferAtNs;
   uint8_t oldPeer[6];memcpy(oldPeer,n.transferPeer,6);
   n.transferAtNs=n.startNs;memcpy(n.transferPeer,remote,6);
   assert(n.bulkWindowPeer(remote,n.startNs) && !n.bulkWindowPeer(local,n.startNs));
   assert(!n.bulkWindowPeer(remote,n.startNs+1048576000ULL));
   n.transferAtNs=oldTransfer;memcpy(n.transferPeer,oldPeer,6);
   for(unsigned i=0;i<16;++i)peer.channels.entries[i]=entry(i==8 || i==9?6:149);
   unsigned regained=0,afterHalfSecond=0;
   for(uint32_t age=0;age<2*1048576;age+=128){
    const auto clock=peer.syncReceivedGp2+age;
    PeerMulticastWindow base,shared;base.consider(peer,clock);shared.consider(peer,clock,true);
    if(shared.peer){
     assert(age<1048576 && (shared.slot==8 || shared.slot==9));
     if(!base.peer && age<498000)++regained;
     if(age>500000)++afterHalfSecond;
    }
   }
   // Align a second sample to the complementary half of the sequence.
   const auto sequence=peer.sync.nextAwSequence;peer.sync.nextAwSequence+=32;
   for(uint32_t age=0;age<1048576;age+=128){
    PeerMulticastWindow base,shared;base.consider(peer,peer.syncReceivedGp2+age);
    shared.consider(peer,peer.syncReceivedGp2+age,true);
    if(!base.peer && shared.peer && age<498000)++regained;
    if(shared.peer && age>500000)++afterHalfSecond;
   }
   peer.sync.nextAwSequence=sequence;assert(regained && afterHalfSecond);
  }
  peer.channels=original;
 }
 {auto session=std::make_unique<NativeDiscoverySession>();auto &d=*session;
  uint64_t now=n.startNs;uint32_t gp2=n.epochGp2;
  while(!n.dataWindowCurrent(gp2,now)){++gp2;now+=1000;assert(now-n.startNs<500000000);}
  assert(d.begin(1,9,5,local,n.startNs,n.endNs));d.open=true;
  auto other=n.peers.peers[0];other.address[5]=3;other.diagnosticId=2;
  for(auto &entry:other.channels.entries)entry.channel=149;
  other.channels.entries[15]=entry(6);n.peers.peers[n.peers.count++]=other;
  for(unsigned i=0;i<2;++i){assert(d.learnPeer(n.peers.peers[i],5,n.modelEpoch,gp2));d.peers[i].prepared=d.peers[i].published=true;}
  d.txHead=d.QueueCapacity-1;d.txCount=4;
  for(unsigned i=0;i<4;++i){const unsigned slot=(d.txHead+i)%d.QueueCapacity;
   memcpy(d.tx[slot].bytes,i%2?remote:other.address,6);d.tx[slot].length=54;d.tx[slot].at=now;d.queueRecords[slot]=uint8_t(1+i);}
  unsigned selected=0;uint8_t id=0;NativeDiscoverySession::Packet packet;
  assert(n.selectWindow(n.startedWindow,d,gp2,now,2821,0,selected)==0&&selected==1);
  assert(n.startedWindow.uid==2821&&n.startedWindow.windowPeer==1&&n.startedWindow.channel6Slots);
  assert(d.takeWindowTx(selected,now,packet,id)&&id==2&&!memcmp(packet.bytes,remote,6));
  assert(n.selectWindow(n.startedWindow,d,gp2,now,2821,0,selected)==0&&selected==2);
  assert(d.takeWindowTx(selected,now,packet,id)&&id==4);
  assert(d.txCount==2&&d.queueRecords[d.txHead]==1&&d.queueRecords[(d.txHead+1)%d.QueueCapacity]==3);
  assert(!d.takeWindowTx(2,now,packet,id)&&!d.takeWindowTx(0,n.endNs,packet,id)&&d.txCount==2);
  // Both traffic classes have time for a complete peer cycle, then expire.
  d.sharedBsd=true;d.txHead=0;d.txCount=2;
  d.tx[0].bytes[0]=0x33;memcpy(d.tx[1].bytes,remote,6);
  const uint64_t late=now+d.QueuedLifetimeNs+1;
  d.tx[0].at=d.tx[1].at=now;
  assert(d.queuedPacketCurrent(d.tx[1],now+d.QueuedLifetimeNs));
  assert(!d.queuedPacketCurrent(d.tx[1],now-1));
  assert(!d.takeWindowTx(1,late,packet,id));
  d.discardExpiredTx(late);
  assert(d.txCount==0&&d.expiredTx==2);
  n.peers.count=1;
 }
 n.dataPrepared=false;assert(!n.dataWindowCurrent(60000,n.startNs+18000000));
 {auto session=std::make_unique<NativeDiscoverySession>();auto &d=*session;const auto now=second+1000000;
  assert(d.begin(1,9,5,local,now,now+2*d.TransferFlowLifetimeNs));d.open=true;
  assert(d.learnPeer(n.peers.peers[0],5,n.modelEpoch,42200));const int i=d.peerIndex(remote);assert(i>=0);
  uint8_t eth[54]={};memcpy(eth,remote,6);memcpy(eth+6,local,6);eth[12]=0x86;eth[13]=0xdd;
  eth[14]=0x60;eth[20]=59;eth[21]=64;assert(nativePeerIpv6FromMac(local,eth+22)&&nativePeerIpv6FromMac(remote,eth+38));
  assert(!d.offer(eth,sizeof(eth),now));d.peers[i].prepared=d.peers[i].published=true;
  assert(d.offer(eth,sizeof(eth),now));NativeDiscoverySession::Packet p;uint8_t id=0;
  assert(d.takeTx(now,p,false,&id)&&p.length==54&&id);
  for(unsigned payload : {0u,517u}){
   uint8_t tcp[591]={};memcpy(tcp,eth,54);tcp[20]=6;const unsigned length=20+payload;
   tcp[18]=uint8_t(length>>8);tcp[19]=uint8_t(length);
   tcp[56]=0x22;tcp[57]=0x42;tcp[66]=0x50;tcp[67]=payload?0x18:0x10;
   d.sharedBsd=true;assert(d.offer(tcp,54+length,now));
   assert(d.takeWindowTx(0,now+d.QueuedLifetimeNs,p,id)&&p.length==54+length&&!memcmp(p.bytes,tcp,p.length));
   assert(!d.retryFront(p.bytes,p.length,0,id,now+d.QueuedLifetimeNs+1,p.at));
  }
  // Replay a confirmed upload delayed across C190's two schedule gaps.
  d.sharedUnicastObserved(remote,n.modelEpoch,now);
  for(unsigned frame=0;frame<48;++frame){
   uint8_t tcp[1514]={};memcpy(tcp,eth,54);tcp[20]=6;tcp[18]=5;tcp[19]=180;
   tcp[54]=0xcb;tcp[55]=0x2f;tcp[56]=0x22;tcp[57]=0x42;tcp[66]=0x50;tcp[67]=0x18;
   tcp[60]=uint8_t(frame);
   assert(d.offer(tcp,sizeof(tcp),now,false,n.modelEpoch));
  }
  for(unsigned frame=0;frame<48;++frame){
   const auto at=now+(frame<45?2010000000ULL:4570000000ULL);
   d.discardExpiredTx(at,true);
   assert(d.takeWindowTx(0,at,p,id) && p.bytes[60]==frame && p.model==n.modelEpoch);
  }
  assert(d.retryFront(p.bytes,p.length,0,id,now+4570000000ULL,now,false,p.model));
  assert(d.takeWindowTx(0,now+4570000001ULL,p,id) && p.at==now && p.softwareRetries==1);
  assert(!d.retryFront(p.bytes,p.length,1,id,now+d.TransferFlowLifetimeNs+1,now,false,p.model));
  d.peers[i].retiring=true;assert(!d.queuedPacketCurrent(p,now+1000));d.peers[i].retiring=false;
  ++d.peers[i].key.epoch;assert(!d.queuedPacketCurrent(p,now+1000));--d.peers[i].key.epoch;
  assert(d.offer(eth,54,now,true));
  const auto sparseDeadline=now+d.txLifetimeNs(true);
  assert(d.takeWindowTx(0,now+d.QueuedLifetimeNs+1,p,id) && p.sparseQuic);
  assert(d.retryFront(p.bytes,p.length,0,id,sparseDeadline,p.at,p.sparseQuic));
  assert(d.takeWindowTx(0,sparseDeadline,p,id) && p.sparseQuic && p.at==now);
  assert(!d.retryFront(p.bytes,p.length,1,id,sparseDeadline+1,p.at,p.sparseQuic));
  assert(d.offer(eth,54,now)&&d.takeTx(now,p));
  NativeDiscoverySession::Packet handshake;
  handshake.length=74;memcpy(handshake.bytes,eth,54);
  handshake.bytes[20]=6;handshake.bytes[19]=20;handshake.bytes[66]=0x50;
  handshake.bytes[56]=0x22;handshake.bytes[57]=0x42;handshake.bytes[67]=0x52;
  assert(n.airDropTcpHandshake(handshake));
  {
   SharedNativeDiscovery cold;
   cold.systemManaged=true;cold.epoch=1;
   auto syn=handshake;syn.bytes[67]=0xc2;
   cold.noteColdSynAck(handshake,1);assert(!cold.coldSynLastNs);
   cold.noteColdSynAck(syn,1);cold.noteColdSynAck(syn,5000000001ULL);
   assert(cold.coldSynFirstNs==1 && cold.coldSynLastNs==5000000001ULL);
   syn.bytes[5]^=1;cold.noteColdSynAck(syn,6000000001ULL);
   assert(cold.coldSynFirstNs==6000000001ULL);
   cold.noteColdSynAck(syn,20000000001ULL);assert(cold.coldSynFirstNs==20000000001ULL);
   cold.epoch=2;cold.noteColdSynAck(syn,22000000001ULL);assert(cold.coldSynLastNs==20000000001ULL);
  }
  handshake.bytes[67]=0x10;
  assert(!n.airDropTcpHandshake(handshake)&&n.airDropTcpHeaderFlags(handshake)==0x10);
  const auto oldAt=n.transferAtNs;
  uint8_t oldPeer[6];memcpy(oldPeer,n.transferPeer,6);
  n.transferAtNs=now;memcpy(n.transferPeer,remote,6);
  assert(n.shortBulkUnicast(handshake,now));
  handshake.softwareRetries=1;assert(!n.shortBulkUnicast(handshake,now));handshake.softwareRetries=0;
  assert(d.offer(eth,54,now)&&!n.transferPeerQueued(d,now));
  assert(d.offer(handshake.bytes,handshake.length,now)&&n.transferPeerQueued(d,now));
  assert(!n.transferPeerQueued(d,now+n.RetargetIntervalNs));
  assert(d.takeTx(now,p)&&d.takeTx(now,p));
  n.transferAtNs=oldAt;memcpy(n.transferPeer,oldPeer,6);
  // An advancing receive ACK replaces only a plain ACK for the same window.
  uint8_t receiveAck[86]={};memcpy(receiveAck,eth,54);
  receiveAck[19]=32;receiveAck[20]=6;
  receiveAck[54]=0x22;receiveAck[55]=0x42;receiveAck[56]=0xee;receiveAck[57]=0x1f;
  receiveAck[66]=0x80;receiveAck[67]=0x10;receiveAck[68]=8;
  memcpy(receiveAck+74,"\x01\x01\x08\x0a",4);
  assert(d.offer(receiveAck,sizeof(receiveAck),now));
  ++receiveAck[65];++receiveAck[71];++receiveAck[85];
  assert(d.offer(receiveAck,sizeof(receiveAck),now+1)&&d.txCount==1);
  assert(d.offer(receiveAck,sizeof(receiveAck),now+2)&&d.txCount==2); // Duplicate ACK.
  ++receiveAck[65];++receiveAck[69];
  assert(d.offer(receiveAck,sizeof(receiveAck),now+3)&&d.txCount==3); // Window update.
  ++receiveAck[65];receiveAck[76]=5;
  assert(d.offer(receiveAck,sizeof(receiveAck),now+4)&&d.txCount==4); // SACK options.
  assert(d.takeTx(now+4,p)&&p.bytes[65]==1&&p.bytes[85]==1);
  while(d.takeTx(now+4,p)){}
  // FIFO within each connection; wrap the ring and rotate among three port pairs.
  d.txHead=d.QueueCapacity-2;
  uint8_t tcp[74]={};memcpy(tcp,eth,54);tcp[20]=6;tcp[19]=20;tcp[66]=0x50;tcp[57]=1;
  tcp[67]=0xc2;tcp[55]=9;tcp[61]=41;
  assert(d.offer(tcp,sizeof(tcp),now));tcp[55]=10;assert(d.offer(tcp,sizeof(tcp),now));
  tcp[67]=2;tcp[55]=9;assert(d.offer(tcp,sizeof(tcp),now+1)&&d.txCount==2);
  tcp[67]=16;tcp[61]=42;assert(d.offer(tcp,sizeof(tcp),now+2)&&d.txCount==2);
  assert(d.takeWindowTx(0,now+3,p,id)&&p.bytes[67]==16&&p.bytes[55]==9&&p.at==now+2);
  assert(d.takeWindowTx(0,now+3,p,id)&&p.bytes[67]==0xc2&&p.bytes[55]==10);
  tcp[55]=9;tcp[67]=2;assert(d.offer(tcp,sizeof(tcp),now));++tcp[61];
  assert(d.offer(tcp,sizeof(tcp),now)&&d.txCount==2); // New ISN is a different handshake.
  assert(d.takeTx(now,p)&&d.takeTx(now,p));
  tcp[67]=0x52;assert(d.offer(tcp,sizeof(tcp),now));tcp[67]=0x12;
  assert(d.offer(tcp,sizeof(tcp),now)&&d.txCount==1);
  ++tcp[65];assert(d.offer(tcp,sizeof(tcp),now)&&d.txCount==2);
  assert(d.takeTx(now,p)&&d.takeTx(now,p));tcp[67]=0;
  for(uint8_t port : {3,3,1,2,1}){tcp[55]=port;assert(d.offer(tcp,sizeof(tcp),now));}
  for(unsigned expected : {3u,1u,2u,3u,1u}){
   const auto selected=n.nextFlowPacket(d,0,now);
   assert(d.takeWindowTx(selected,now,p,id)&&p.bytes[55]==expected);
   n.lastTcpFlow[i]=n.tcpFlow(p);
  }
  tcp[55]=1;assert(d.offer(tcp,sizeof(tcp),now));
  assert(d.offer(eth,sizeof(eth),now));tcp[55]=2;assert(d.offer(tcp,sizeof(tcp),now));
  assert(n.nextFlowPacket(d,0,now)==0); // A non-TCP packet is an ordering boundary.
  assert(d.takeWindowTx(0,now,p,id));
  assert(d.retryFront(p.bytes,p.length,0,id,now+10,p.at));
  assert(d.takeWindowTx(0,now+11,p,id)&&p.at==now&&p.softwareRetries==1);
  assert(d.takeTx(now,p)&&p.length==54); // Keep the Ethernet fixture below.
  uint8_t emitted[80];size_t len=0;assert(encodeData(p.bytes,p.length,local,0,0,emitted,sizeof(emitted),len)==DataError::Ok&&len==80);
  uint8_t decoded[54];size_t used=0;uint16_t sequence=0;
  assert(decodeData(emitted,len,remote,local,decoded,sizeof(decoded),used,sequence,true)==DataError::Ok&&!memcmp(decoded,eth,54));
  NativePeerKey destination;memcpy(destination.mac,local,6);destination.generation=5;destination.epoch=9;
  assert(nativePeerIpv6FromMac(local,destination.ip));uint8_t raw[128]={};
  assert(nativePeerProbeFrame(destination,remote,1,1,raw+48,80,len));raw[0]=80;raw[7]=0x11;raw[12]=3;raw[34]=6;
  uint8_t normalized[80];assert(sharedDataRx(raw,sizeof(raw),decodeRawRx(raw,sizeof(raw),true),normalized,sizeof(normalized),used));
  assert(!d.receive(normalized,used,now,9,false)&&!d.rxCount);
  assert(d.receive(normalized,used,now,9,true)&&d.takeRx(now,9,p)&&p.length==54&&!memcmp(p.bytes,local,6));
  d.close();assert(!d.offer(eth,54,now)&&!d.takeRx(now,9,p)&&!d.rxCount&&!d.txCount);
 }
 uint8_t wire[600];auto bytes=advertisement(wire,80000);
 assert(n.observe(wire,bytes,81200,start+80200000)&&n.peers.peers[0].diagnosticId==1&&n.nextPeerId==1);
 bytes=advertisement(wire,90000,local);assert(!n.observe(wire,bytes,91200,start+90200000)&&n.nextPeerId==1);
 wire[0]=0;assert(!n.observe(wire,bytes,91200,start+90200000)&&n.nextPeerId==1);
 for(unsigned failure=0;failure<15;++failure){
  ItlP2p::SharedControlSession bad=c;SharedNativeDiscovery target;
  assert(target.begin(ticket(),1,9,local,second+1000000,c.endNs));uint64_t now=second+1000000;
  switch(failure){case 0:bad.active=true;break;case 1:bad.nativeIdentity=false;break;case 2:bad.reason=1;break;
   case 3:++bad.resourceSerial;break;case 4:++bad.generation;break;case 5:++bad.dma;break;case 6:bad.peerLocal[5]^=4;break;
   case 7:bad.peerLastNs=now+1;break;case 8:now+=2000000001ULL;break;case 9:bad.peerModel.count=0;break;
   case 10:bad.peerModel.peers[0].diagnosticId=0;break;case 11:--bad.schedule.completed;break;
   case 12:--bad.endNs;break;case 13:target.stopping=true;break;case 14:now=target.endNs;break;}
  assert(!target.importBootstrap(bad,now)&&!target.modelHostNs&&!target.peers.count&&!target.bootstrapSeeded&&!target.roleAccepted);
 }
 {ItlP2p::SharedControlSession one;bootstrap(one,1);SharedNativeDiscovery target;
  assert(target.begin(ticket(),1,9,local,second+1000000,one.endNs)&&target.importBootstrap(one,second+1000000));
  assert(!selects(target.peers.peers[0]));}
 {SharedNativeDiscovery fresh;assert(fresh.begin(ticket(),1,9,local,start,c.endNs));
  bytes=advertisement(wire,0);assert(fresh.observe(wire,bytes,1200,start+200000)&&fresh.nextPeerId==1&&!selects(fresh.peers.peers[0]));
  bytes=advertisement(wire,40000);assert(fresh.observe(wire,bytes,41200,second+200000)&&selects(fresh.peers.peers[0]));
  const auto epochBefore=fresh.modelEpoch;
  assert(!fresh.observe(wire,1,2101100,start+2100100000ULL));
  assert(fresh.modelEpoch==epochBefore && fresh.peers.count==1);
  bytes=advertisement(wire,2100000);assert(fresh.observe(wire,bytes,2101200,start+2100200000ULL));
  assert(fresh.peers.count==1&&fresh.peers.peers[0].diagnosticId==2&&!selects(fresh.peers.peers[0]));
  peerTableReset(fresh.peers);fresh.nextPeerId=UINT32_MAX;
  assert(!fresh.observe(wire,bytes,2101201,start+2100201000ULL)&&fresh.stopping);}
 std::printf("PASS real history/IDs, same-ticket handoff, invalid/stale imports, no invented timing/role, expiry/overflow; control=%zu native=%zu peer=%zu\n",sizeof(c),sizeof(n),sizeof(PeerTable));
}
