// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "NativeReceivePolicy.hpp"
#include "MdnsMulticast.hpp"
#include "NativeMifService.hpp"
#include "NativeSyncProfile.hpp"
#include "RawRxMetadata.hpp"
#include "NativePeerRegistration.hpp"
#include "NativePeerInventory.hpp"
#include "PeerTable.hpp"
struct ItlIbssTxPort;
namespace ItlAwdl {
// All methods are serialized by the HAL gate. The native-control job pins owner.
struct NativeDiscoverySession {
 NativeMifService mifService;
 struct PeerState {
  NativePeerKey key;
  uint32_t synSequence=0;uint16_t synPort=0;bool preparing=false,prepared=false;
  uint64_t lastUnicastNs=0,synAt=0,synAckAt=0,incomingSynAt=0,lastBaConfirmedNs=0,publishRetryNs=0;
  bool published=false,retiring=false,synRetried=false;uint16_t incomingPort=0;
 };
 static constexpr unsigned PeerCapacity=kMaxPeers;
 unsigned peerCapacity()const{return sharedBsd?PeerCapacity:NativePeerInventory::Capacity;}
 static constexpr uint64_t TransferFlowLifetimeNs=10000000000ULL;
 PeerState peers[PeerCapacity];NativePeerInventory inventory;
 bool peerPreparing=false,peerPrepared=false,peerPublished=false,peerFlight=false;
 unsigned flightPeer=PeerCapacity;
 void updatePeers(){peerPreparing=peerPrepared=peerPublished=false;for(const auto &p:peers){peerPreparing|=p.preparing;peerPrepared|=p.prepared;peerPublished|=p.published;}}
 int peerIndex(const uint8_t *mac)const{for(unsigned i=0;i<peerCapacity();++i)if(peers[i].key.valid()&&!memcmp(peers[i].key.mac,mac,6))return int(i);return -1;}
 bool publicationMatches(unsigned slot,uint64_t session,const NativePeerKey &key)const{
  if(slot>=peerCapacity() || !open || closed || epoch!=session || generation!=key.generation)return false;
  const auto &p=peers[slot];
  // The scoped BSD neighbor uses the MAC and IPv6 address. Reacquiring RF timing
  // changes the model epoch without replacing that neighbor's generation or owner.
  return p.prepared && !p.published && !p.retiring && p.key.generation==key.generation &&
         (sharedBsd || p.key.epoch==key.epoch) && !memcmp(p.key.mac,key.mac,6) && !memcmp(p.key.ip,key.ip,16);
 }
 bool retryPeerPublication(unsigned slot,uint64_t session,const NativePeerKey &key,uint64_t now){
  if(!sharedBsd || !publicationMatches(slot,session,key))return false;
  peers[slot].publishRetryNs=now+uint64_t(kPeerTimeoutUs)*1000;
  ++peerPublicationRetries;
  return true;
 }
 // A returning peer may renegotiate before the first TLS data reaches the host.
 uint64_t recentBaAgreement(const uint8_t *mac,uint64_t now)const{
  const int index=peerIndex(mac);
  if(index<0 || peers[index].retiring || !peers[index].published)return 0;
  const auto at=peers[index].lastBaConfirmedNs;
  return at && now>=at && now-at<600000000000ULL?at:0;
 }
 uint64_t peerWindowEnd=0,maxPeerTxQueueNs=0,maxPeerRxQueueNs=0;
 uint32_t peerSubmitted=0,peerCompleted=0,peerFailures=0,peerDelivered=0,peerRetryExhausted=0,peerSoftwareRetries=0;
 uint8_t peerRecord=0;
 uint32_t peerPublicationRetries=0;
 bool localUnicast(const uint8_t *eth,size_t n,bool outgoing)const{
  if(!eth||n<54||n>kEtherDataMax||dataBe16(eth+12)!=0x86dd||!dataIpv6(eth+14,n-14))return false;
  const auto src=eth+6,dst=eth;
  return !memcmp(outgoing?src:dst,local,6)&&nativePeerIdentity(src,eth+22)&&
   nativePeerIdentity(dst,eth+38)&&memcmp(src,dst,6);
 }
 bool peerPacket(const uint8_t *eth,size_t n,bool outgoing)const{
  if(!localUnicast(eth,n,outgoing))return false;
  const int i=peerIndex(outgoing?eth:eth+6);
  return i>=0&&!memcmp(outgoing?eth+38:eth+22,peers[i].key.ip,16);
 }
 uint64_t incomingOpen(const uint8_t *mac,uint64_t now,unsigned port=0)const{
  const int i=peerIndex(mac);
  if(i<0 || !peers[i].published || peers[i].retiring || (port && port!=peers[i].incomingPort))return 0;
  const auto at=peers[i].incomingSynAt;
  return at && now>=at && now-at<5000000000ULL?at:0;
 }
 // Track the inbound open before TLS supplies a full-size packet.
 void notePeerHandshake(const uint8_t *eth,size_t n,bool receive,uint64_t now){
  if(!sharedBsd || n<74 || eth[20]!=6 || dataBe16(eth+18)!=n-54 ||
     (eth[66]>>4)<5 || size_t(eth[66]>>4)*4>n-54)return;
  const unsigned flags=eth[67]&0x3f;
  const bool payload=size_t(eth[66]>>4)*4<n-54;
  // Keep the same incoming 8770 connection through a slow TLS handshake.
  // Only inbound payload with an ACK can renew a still-live SYN. A reply
  // to our own discovery, a pure ACK or a different port cannot extend it.
  if(receive && dataBe16(eth+56)==8770 && dataBe16(eth+54) &&
     incomingOpen(eth+6,now,dataBe16(eth+54))){
   const int i=peerIndex(eth+6);
   if(i>=0){
    if(flags&5){peers[i].incomingSynAt=0;peers[i].incomingPort=0;}
    else if(payload && (flags&0x37)==0x10)peers[i].incomingSynAt=now;
   }
  }
  if(payload)return;
  if(receive && flags==2 && dataBe16(eth+56)==8770){
   const int i=peerIndex(eth+6);
   if(i>=0 && peers[i].published && !peers[i].retiring){
    peers[i].incomingSynAt=now;peers[i].incomingPort=dataBe16(eth+54);
   }
   return;
  }
  if(flags!=(receive?0x12:2) || dataBe16(eth+(receive?54:56))!=8770)return;
  const int index=peerIndex(eth+(receive?6:0));if(index<0)return;
  auto &p=peers[index];const auto port=dataBe16(eth+(receive?56:54));
  const auto seq=eth+(receive?62:58);
  const uint32_t sequence=(uint32_t(dataBe16(seq))<<16)|dataBe16(seq+2);
  if(receive){
   if(p.synAt && now>=p.synAt && now-p.synAt<TransferFlowLifetimeNs &&
      p.synPort==port && sequence==p.synSequence+1u){
    p.synAckAt=now;p.synAt=0;p.synRetried=false;
   }
   return;
  }
  p.synRetried=p.synAt && now>=p.synAt && now-p.synAt<TransferFlowLifetimeNs &&
      p.synPort==port && p.synSequence==sequence;
  p.synAt=now;p.synPort=port;p.synSequence=sequence;
 }
 const PeerState *otherPeerAwaitingSynAck(const uint8_t *owner,uint64_t now,uint64_t lifetime=TransferFlowLifetimeNs)const{
  for(const auto &p:peers)
   if(p.published && !p.retiring && p.synRetried && now>=p.synAt &&
      now-p.synAt<lifetime && memcmp(p.key.mac,owner,6))return &p;
  return nullptr;
 }
 // A system-visible AirDrop service needs a link-layer peer mapping before it
 // can originate a unicast connection. Learn that mapping from an already
 // validated AWDL sync advertisement instead of requiring the peer to send a
 // unicast packet to us first.
 bool learnPeer(const Peer &peer,uint32_t gen,uint32_t model,uint32_t nowGp2,uint8_t channel=6,PeerTable *sharedModel=nullptr,uint64_t now=0,const uint8_t *transferPeer=nullptr){
  if(!open||closed||!gen||!model||gen!=generation||!peer.hasSync||!peer.hasChannels||
     nowGp2-peer.lastSeenGp2>kPeerTimeoutUs)return false;
  bool visits=false;
  for(unsigned i=0;i<peer.channels.count;++i)visits|=peer.channels.entries[i].channel==channel;
  if(!visits)return false;
  NativePeerKey key;
  memcpy(key.mac,peer.address,6);key.generation=gen;key.epoch=model;
  if(!nativePeerIpv6FromMac(key.mac,key.ip))return false;
  const int existing=peerIndex(key.mac);
  if(existing>=0){
   if(peers[existing].retiring)return false;
   auto &old=peers[existing].key;
   if(memcmp(old.ip,key.ip,16))return false;
   if(old.epoch!=model || old.generation!=gen){
    fullScanAt=0;peers[existing].lastUnicastNs=0;peers[existing].synAt=peers[existing].synAckAt=peers[existing].incomingSynAt=peers[existing].lastBaConfirmedNs=0;peers[existing].synRetried=false;peers[existing].incomingPort=0;
   }
   if(peers[existing].publishRetryNs && now>=peers[existing].publishRetryNs)
    peers[existing].publishRetryNs=0; // A fresh advertisement can retry the rolled-back notice.
   old.generation=gen;old.epoch=model;
   inventory.refreshEpoch(key);
   return true;
  }
  for(unsigned i=0;i<peerCapacity();++i)if(!peers[i].key.valid()){
   auto &entry=peers[i];entry.key=key;entry.preparing=entry.prepared=entry.published=false;
   return true;
  }
  if(sharedModel)retireStaleSharedPeer(*sharedModel,nowGp2,now,transferPeer);
  return false;
 }
 // The shared backend uses one firmware station/queue for all BSD peers.
 // Keep the slot reserved until the dispatcher withdraws the scoped neighbor.
 void retireStaleSharedPeer(PeerTable &model,uint32_t gp2,uint64_t now,const uint8_t *transferPeer){
  if(!sharedBsd || !open || closed)return;
  for(const auto &entry:peers)if(!entry.key.valid() || entry.retiring)return;
  PeerState *oldest=nullptr;
  for(auto &entry:peers){
   if((!entry.published && !entry.publishRetryNs) || entry.preparing)continue;
   const auto *live=peerTableFind(model,entry.key.mac);
   if(live && gp2-live->lastSeenGp2<=kPeerTimeoutUs)continue;
   // Sync freshness gates radio scheduling. Recent bidirectional link evidence
   // can keep the BSD neighbor registered through a short sync reception gap.
   if(entry.lastUnicastNs && now>=entry.lastUnicastNs &&
      now-entry.lastUnicastNs<TransferFlowLifetimeNs)continue;
   if(transferPeer && !memcmp(transferPeer,entry.key.mac,6))continue;
   bool queued=false;
   for(unsigned i=0;i<txCount;++i){
    const auto &packet=tx[(txHead+i)%QueueCapacity];
    if(!memcmp(packet.bytes,entry.key.mac,6) && queuedPacketCurrent(packet,now)){queued=true;break;}
   }
   if(queued)continue;
   if(!oldest || entry.lastUnicastNs<oldest->lastUnicastNs)oldest=&entry;
  }
  if(oldest){
   fullScanAt=0;
   oldest->retiring=true;
   oldest->prepared=oldest->published=false;
   updatePeers();
  }
 }
 // A live firmware agreement can carry already registered unicast traffic across
 // a control-frame gap. This evidence never supplies timing for radio scheduling.
 bool recentPublishedUnicast(const uint8_t *mac,uint32_t model,uint64_t now)const{
  const int index=peerIndex(mac);
  if(index<0)return false;
  const auto &p=peers[index];
  return sharedBsd && open && !closed && p.prepared && p.published && !p.retiring &&
         p.key.generation==generation && p.key.epoch==model && p.lastUnicastNs &&
         now>=p.lastUnicastNs && now-p.lastUnicastNs<=uint64_t(kPeerTimeoutUs)*1000;
 }
 void sharedUnicastObserved(const uint8_t *mac,uint32_t model,uint64_t now){
  if(!sharedBsd || !open || closed)return;
  const int slot=peerIndex(mac);
  if(slot<0)return;
  auto &entry=peers[slot];
  if(entry.published && !entry.retiring && entry.key.epoch==model)entry.lastUnicastNs=now;
 }
 void completeSharedPeerRetirement(unsigned slot){
  auto &entry=peers[slot];
  if(!entry.retiring)return;
  for(auto &history:seen)if(history.valid && !memcmp(history.mac,entry.key.mac,6))history={};
  entry={};
  updatePeers();
 }
 bool acceptsTx(const uint8_t *eth,size_t n)const{
  if(mdnsMulticastEthernet(eth,n,local))return true;
  if(!peerPacket(eth,n,true))return false;
  const auto &p=peers[peerIndex(eth)];return p.prepared&&p.published;
 }
 struct Packet {uint8_t bytes[kEtherDataMax]={};size_t length=0;uint64_t at=0;uint32_t model=0;uint8_t softwareRetries=0;bool sparseQuic=false,windowRetry=false;
  bool basicRetry()const{return softwareRetries && !(softwareRetries==1 && windowRetry);}
 };
 static constexpr uint64_t RxLifetimeNs=500000000ULL;
 struct EarlyOpen {
  Packet packet;
  uint32_t gp2=0;
  uint16_t sequence=0;
  uint8_t channel=0;
 } earlyOpen;
 uint32_t earlyHeld=0,earlyReleased=0,earlyExpired=0;
 bool registeredOpen(const Packet &p)const{
  if(p.length<74 || !localUnicast(p.bytes,p.length,false))return false;
  const auto transport=p.bytes+54;
  const auto port=dataBe16(transport+2);
  if(!port || !dataBe16(transport))return false;
  if(p.bytes[20]==6)
   return (port==8770 || port==mifService.currentCompanionPort()) && (transport[13]&0x3f)==2 &&
    (transport[12]>>4)>=5 && size_t(transport[12]>>4)*4==p.length-54;
  return p.bytes[20]==17 && port==mifService.quicPort && mifService.revision==currentOobRevision() &&
   dataBe16(transport+4)==p.length-54 && dataBe16(transport+6) && quicInitial(transport+8,p.length-62);
 }
 void expireEarlyOpen(uint32_t model,uint8_t channel,uint64_t now){
  const auto &p=earlyOpen.packet;
  if(p.length && (p.model!=model || channel!=earlyOpen.channel || now<p.at || now-p.at>=RxLifetimeNs)){
   earlyOpen.packet.length=0;++earlyExpired;
  }
 }
 struct Seen {
  uint8_t mac[6]={};bool valid=false;
  uint16_t sequence[2][4]={};bool received[2][4]={};
  bool accept(uint16_t word,bool multicast,bool removeDuplicates){
   const unsigned domain=multicast?1:0,ac=(word>>12)&3;
   const uint16_t next=word&4095;
   // Native awdlLllcInput rejects only delta zero when duplicate removal is enabled.
   // Its bitmap shifts/reset have no other admission effect in this path.
   if(received[domain][ac]&&sequence[domain][ac]==next&&removeDuplicates)return false;
   sequence[domain][ac]=next;received[domain][ac]=true;return true;
  }
 };
 bool removeDuplicatesRx=false;
 uint32_t expiredTx=0;
 enum ExpirySite:uint8_t {QueueHead=1,QueueCompaction,Retry,WindowReturn};
 struct ExpiryRecord {
  uint64_t offeredNs,expiredNs;
  uint8_t destination[6],protocol,retries;
  uint16_t sourcePort,destinationPort,bytes;
  uint8_t site,sparseQuic;
 };
 static_assert(sizeof(ExpiryRecord)==32,"expiry collector layout");
 static constexpr unsigned ExpiryCapacity=64;
 ExpiryRecord expiryRecords[ExpiryCapacity]={};
 void recordExpiry(const uint8_t *eth,size_t bytes,uint8_t retries,uint64_t offeredNs,uint64_t now,ExpirySite site,bool sparseQuic){
  auto &r=expiryRecords[expiredTx++%ExpiryCapacity];
  r={};r.offeredNs=offeredNs;r.expiredNs=now;r.site=site;r.sparseQuic=sparseQuic;r.retries=retries;r.bytes=uint16_t(bytes);
  if(bytes>=6)memcpy(r.destination,eth,6);
  if(bytes<54 || dataBe16(eth+12)!=0x86dd || (eth[14]>>4)!=6)return;
  r.protocol=eth[20];
  if(bytes>=58 && (r.protocol==6 || r.protocol==17)){
   r.sourcePort=dataBe16(eth+54);r.destinationPort=dataBe16(eth+56);
  }
 }
 uint64_t peerTxResults[16]={};
 uintptr_t owner=0;uint64_t epoch=0,startNs=0,endNs=0;uint32_t generation=0;
 uint8_t local[6]={};bool used=false,open=false,closed=false,sharedBsd=false;uint8_t pairedTxPending=0;
 // Leave room for a reorder release behind two windows awaiting BSD delivery.
 static constexpr unsigned RxCapacity=3*kRxBaWindowCapacity, LegacyRxCapacity=16;
 unsigned rxLimit()const{return sharedBsd?RxCapacity:LegacyRxCapacity;}
 // Keep enough host packets for the peer's next channel visit.  The earlier
 // four-frame value was only an experiment default; Owly's working driver
 // allows 128 queued unicast frames.  One extra slot stays reserved so a
 // failed in-flight frame can return even when the ordinary queue is full.
 static constexpr unsigned MaxQueued=128,OtherPeerCapacity=kRxBaWindowCapacity;
 static constexpr unsigned QueueCapacity=MaxQueued+OtherPeerCapacity+1;
 uint32_t mixedAdmissions=0,nonHeadRemovals=0,rxFollowupBatches=0;
 static constexpr uint64_t QueuedLifetimeNs=2000000000ULL;
 static constexpr uint64_t txLifetimeNs(bool sparseQuic){
  return sparseQuic?uint64_t(3)*kChannelSequenceSlots*NativeSyncProfile::periodUs*1000:QueuedLifetimeNs;
 }
// Bounded requeue attempts per copied BSD frame.
static constexpr uint8_t MaxSoftwareRetries=8;
 uint64_t fullScanAt=0,fullFreshThrough=0;
 uint32_t fullScans=0,fullScanSkips=0,fullOffers=0;
 Packet tx[QueueCapacity],rx[RxCapacity];unsigned txHead=0,txCount=0,rxHead=0,rxCount=0,rxHighWater=0;
 uint32_t offered=0,rejected=0,submitted=0,completed=0,failed=0,received=0,delivered=0,inputErrors=0;
 uint32_t peerWindowTx=0,txWindowPeer[16]={};
 uint8_t txWindowSlot[16]={};
 uint32_t modelEpoch=0;Seen seen[16];uint16_t wifiSequence=0,awdlSequence=0;
 // Per-epoch trace of copied BSD packets; no payload or kernel pointers exported.
 enum TxState:uint8_t {Queued=1,Submitted,Drained,Expired,ClosedQueued,NoCredit,PrepareFailed,TransportFailed,QueueFullAtOffer,RetryExhausted,WindowMiss};
 enum TxWait:uint8_t {Budget=1,Busy=2,Window=4};
 struct TxRecord {uint16_t dnsBytes=0,checksum=0;uint8_t response=0,state=0,wait=0;};
 TxRecord trace[24];unsigned traceCount=0,traceOverflow=0;
 uint8_t queueRecords[QueueCapacity]={},inFlightRecord=0;
 // Bounded metadata only; no packet payload or kernel addresses.
 uint32_t rxAddressedLocal=0,rxAddressedGroup=0,rxAddressedForeign=0;
 uint32_t rxDecodeReasons[8]={};uint64_t rxLocalReject[8]={};unsigned rxLocalRejectCount=0;
 // Per-stage local-destination observations survive detail-trace truncation.
 uint32_t rxTarget[RawStageCount]={},rxTargetPlain[RawStageCount]={},rxTargetFirstUs[RawStageCount]={};
 uint64_t rxTargetFirst[RawStageCount]={};
 void observeRaw(unsigned stage,const RawRxMetadata &m,uint32_t gen,uint64_t now){
  if(!used||!open||closed||gen!=generation||now<startNs||now>=endNs||
     stage>=RawStageCount||m.channel!=6||!m.lengthValid||!m.fcValid||
     !m.addressValid||memcmp(m.receiver,local,6))return;
  if(!rxTarget[stage]){
   rxTargetFirst[stage]=uint64_t(m.frameControl&0xffff)|(uint64_t(m.length&0xffff)<<16)|
      (uint64_t(m.statusValid?m.status:0)<<32);
   const uint64_t us=(now-startNs)/1000;
   rxTargetFirstUs[stage]=us>UINT32_MAX?UINT32_MAX:uint32_t(us);
  }
  if(rxTarget[stage]!=UINT32_MAX)++rxTarget[stage];
  if(plain(uint16_t(m.frameControl))&&rxTargetPlain[stage]!=UINT32_MAX)++rxTargetPlain[stage];
 }
 uint32_t repliesSubmitted=0,aliasRejected=0,rxLocalSyn=0,rxLocalNd=0;
 static bool dnsResponse(const uint8_t *eth,size_t n){return eth&&n>=74 && eth[20]==17 && dataBe16(eth+56)==5353 && (eth[64]&0x80);}
 void state(uint8_t id,TxState st){if(id && id<=traceCount)trace[id-1].state=st;}
 void waiting(TxWait why){for(unsigned i=0;i<txCount;i++){auto id=queueRecords[(txHead+i)%QueueCapacity];if(id)trace[id-1].wait|=why;}}
 void observeLocalTransport(const uint8_t *eth,size_t n){
  if(n<14+40)return;
  const uint8_t *ip=eth+14;
  const uint8_t destination[]={0xfe,0x80,0,0,0,0,0,0,uint8_t(local[0]^2),local[1],local[2],0xff,0xfe,local[3],local[4],local[5]};
  if(ip[6]==6 && n>=74 && !memcmp(ip+24,destination,16) && dataBe16(ip+42)==8770 &&
     ip[52]>>4>=5 && size_t(ip[52]>>4)*4<=n-54 && (ip[53]&0x12)==2)++rxLocalSyn;
  if(ip[6]==58 && ip[7]==255 && n>=78 && (ip[40]==135||ip[40]==136) && !ip[41] && !memcmp(ip+48,destination,16))++rxLocalNd;
 }
 // Per-open channel-six data counters, independent of the truncated detail trace.
 enum RxStage {RawData,RawPlain,CommonData,CommonPlain,CommonChained,EntryPlain,ShortFrame,NotReady,StalePeer,QueueFull,Envelope,Mdns,HistoryFull,Sequence,RxStages};
 uint32_t counts[RxStages]={},txElapsed[16]={};
 void count(RxStage k){if(counts[k]!=UINT32_MAX)++counts[k];}
 static bool plain(uint16_t fc){return ((fc&255)==8||(fc&255)==0x88)&&!(fc&0xc700);}
 void observe(bool raw,uint16_t fc,bool whole=true){
  if(!open||closed||(fc&15)!=8)return;
  count(raw?RawData:CommonData);
  if(plain(fc)){count(raw?RawPlain:CommonPlain);if(!raw&&!whole)count(CommonChained);}
 }
 ItlIbssTxPort *port=nullptr;
 bool controlRetired=false;
 bool dataRetired(uint64_t previousEpoch)const{
  return used && epoch==previousEpoch && closed && !open &&
         !port && !peerPreparing && !peerPrepared && !peerPublished && !peerFlight && !peerFailures &&
         !txCount && !rxCount && !inputErrors;
 }
 bool canRearmData(uint64_t previousEpoch)const{
  return dataRetired(previousEpoch)&&!failed;
 }
 bool canRearm(uint64_t previousEpoch)const{
  return canRearmData(previousEpoch)&&controlRetired;
 }
 bool canRearmShared(uint64_t previousEpoch)const{
  // A failed packet is historical after shared DMA, queues and callback pins retire.
  return dataRetired(previousEpoch)&&controlRetired;
 }
 void resetAfterRetirement(){
  // All members are scalars or inline packet buffers; no destructor, resource, or kernel stack temporary.
  static_assert(__is_trivially_copyable(NativeDiscoverySession),"revisit ownership before resetting");
  const auto nextWifi=wifiSequence, nextAwdl=awdlSequence;
  memset(this,0,sizeof(*this));
  wifiSequence=nextWifi;
  awdlSequence=nextAwdl;
 }
 bool begin(uintptr_t object,uint64_t searchEpoch,uint32_t gen,const uint8_t *address,uint64_t now,uint64_t end,bool receiveValidation=false){
  if(used||!object||!searchEpoch||!gen||!dataUnicast(address)||!now||end<=now||end-now>nativeReceiveLimit(receiveValidation))return false;
  owner=object;epoch=searchEpoch;generation=gen;startNs=now;endNs=end;memcpy(local,address,6);used=true;return true;
 }
 bool matches(uintptr_t object,uint64_t searchEpoch,uint32_t gen,uint64_t now)const{
  return used&&!closed&&owner==object&&epoch==searchEpoch&&generation==gen&&now>=startNs&&now<endNs;
 }
 void close(){
  for(unsigned i=0;i<txCount;i++)state(queueRecords[(txHead+i)%QueueCapacity],ClosedQueued);
  open=false;closed=true;earlyOpen.packet.length=0;txCount=rxCount=0;inventory.close();
 }
 // An advancing cumulative ACK may replace a queued ACK with the same
 // window, provided neither carries selective ACK or ECN feedback.
 static bool plainCumulativeAck(const uint8_t *eth,size_t n){
  const unsigned header=(eth[66]>>4)*4;
  return eth[67]==0x10 && !(eth[66]&15) &&
   (header==20 || (header==32 && n>=86 && !memcmp(eth+74,"\x01\x01\x08\x0a",4))) &&
   54+header==n && dataBe16(eth+18)==header;
 }
 // Keep three duplicate ACKs for fast retransmit. Only the tail of a queued
 // run reporting the same hole and a growing first SACK block is superseded.
 bool extendsQueuedSackRun(const uint8_t *eth,size_t n,uint64_t now)const{
  if(txCount<4 || (n!=98 && n!=106 && n!=114) ||
     eth[66]!=((n-54)/4)<<4 || eth[67]!=16 ||
     memcmp(eth+74,"\x01\x01\x08\x0a",4) || memcmp(eth+86,"\x01\x01\x05",3) ||
     eth[89]!=n-88)return false;
  auto word=[](const uint8_t *p){return (uint32_t(dataBe16(p))<<16)|dataBe16(p+2);};
  const auto ack=word(eth+62),left=word(eth+90)-ack,right=word(eth+94)-ack;
  if(!left || left>=right || right>=0x80000000u)return false;
  for(size_t i=98;i<n;i+=8){
   const auto lo=word(eth+i)-ack,hi=word(eth+i+4)-ack;
   if(!lo || lo>=hi || hi>=left)return false;
  }
  for(unsigned back=1;back<=4;++back){
   const auto &p=tx[(txHead+txCount-back)%QueueCapacity];
   if(p.length!=n || p.softwareRetries || !queuedPacketCurrent(p,now) ||
      memcmp(p.bytes,eth,70) || memcmp(p.bytes+72,eth+72,6) ||
      memcmp(p.bytes+82,eth+82,12) || memcmp(p.bytes+98,eth+98,n-98))return false;
   const auto oldRight=word(p.bytes+94)-ack;
   if(oldRight<=left || oldRight>=right || word(eth+78)-word(p.bytes+78)>=0x80000000u)return false;
  }
  return true;
 }
 uint32_t foldedFeedback=0,fullFeedback=0,extendedTcpWaits=0;
 // Under pressure a newer cumulative ACK can also cover a changed
 // nonzero window or a SACK whose entire positive range is now contiguous.
 // Keep zero-window transitions, DSACK, ECN, retries and unknown options.
 bool coversFeedback(const Packet &p,const uint8_t *eth,size_t n,uint64_t now)const{
  if(txCount<MaxQueued/4 || p.softwareRetries || !queuedPacketCurrent(p,now) ||
     !plainCumulativeAck(eth,n) || n!=86 || p.length<86 ||
     !dataBe16(eth+68) || !dataBe16(p.bytes+68) || memcmp(eth+22,p.bytes+22,36) ||
     p.bytes[67]!=16 || (p.bytes[66]&15) || (p.bytes[66]>>4)*4u+54!=p.length ||
     dataBe16(p.bytes+18)!=p.length-54 || memcmp(eth+74,p.bytes+74,4))return false;
  auto word=[](const uint8_t *v){return (uint32_t(dataBe16(v))<<16)|dataBe16(v+2);};
  const uint32_t old=word(p.bytes+62),delta=word(eth+62)-old;
  if(!delta || delta>=0x80000000u || word(eth+78)-word(p.bytes+78)>=0x80000000u)return false;
  if(p.length==86)return true;
  if((p.length!=98 && p.length!=106 && p.length!=114) ||
     memcmp(p.bytes+86,"\x01\x01\x05",3) || p.bytes[89]!=p.length-88)return false;
  for(unsigned i=90;i<p.length;i+=8){
   const auto l=word(p.bytes+i)-old,r=word(p.bytes+i+4)-old;
   if(!l || l>=r || r>delta)return false;
   for(unsigned j=90;j<i;j+=8)
    if(l<word(p.bytes+j+4)-old && r>word(p.bytes+j)-old)return false;
  }
  return true;
 }
 // Preserve same-flow ordering while replacing queued handshake retransmits
 // or a cumulative ACK that a later ACK fully covers.
 bool replaceQueuedTcpControl(const uint8_t *eth,size_t n,uint64_t now){
  if(!sharedBsd || (eth[0]&1) || n<74 || eth[20]!=6 ||
     ((eth[67]&0x3f)!=2 && (eth[67]&0x3f)!=0x12 && eth[67]!=16) || dataBe16(eth+18)!=n-54 ||
     (eth[66]>>4)<5 || size_t(eth[66]>>4)*4!=n-54)return false;
  for(unsigned offset=txCount;offset;--offset){
   auto &p=tx[(txHead+offset-1)%QueueCapacity];
   if(memcmp(eth,p.bytes,6))continue;
   // An unparsed packet to this peer is an ordering boundary.
   if(p.length<74 || p.bytes[20]!=6)return false;
   if(memcmp(eth+54,p.bytes+54,4))continue;
   const uint32_t oldSeq=(uint32_t(dataBe16(p.bytes+58))<<16)|dataBe16(p.bytes+60);
   const uint32_t seq=(uint32_t(dataBe16(eth+58))<<16)|dataBe16(eth+60);
   if(dataBe16(eth+54)==8770 && p.bytes[67]==0x10 && eth[67]==0x10){
    if(offset==txCount && extendsQueuedSackRun(eth,n,now)){
     memcpy(p.bytes,eth,n);p.at=now;return true;
    }
    if(!plainCumulativeAck(eth,n) || !plainCumulativeAck(p.bytes,p.length) ||
       n!=p.length || seq!=oldSeq || memcmp(eth+68,p.bytes+68,2)){
     if(seq!=oldSeq || !coversFeedback(p,eth,n,now))return false;
     ++foldedFeedback;
    }
    const uint32_t ack=(uint32_t(dataBe16(eth+62))<<16)|dataBe16(eth+64);
    const uint32_t oldAck=(uint32_t(dataBe16(p.bytes+62))<<16)|dataBe16(p.bytes+64);
    if(!uint32_t(ack-oldAck) || uint32_t(ack-oldAck)>=0x80000000u)return false;
   }else{
    const bool synAck=(eth[67]&0x3f)==0x12;
    if((p.bytes[67]&0x3f)!=(synAck?0x12:2) || (synAck && memcmp(eth+62,p.bytes+62,4)) ||
       (p.bytes[66]>>4)<5 || size_t(p.bytes[66]>>4)*4!=p.length-54 ||
       dataBe16(p.bytes+18)!=p.length-54 || seq!=oldSeq+uint32_t(eth[67]==16))return false;
   }
   memcpy(p.bytes,eth,n);p.length=n;p.at=now;p.softwareRetries=0;p.windowRetry=false;return true;
  }
  return false;
 }
 // One external BSD writer can reserve the next ordinary credit while it sleeps.
 uint32_t waitingPorts=0,creditWaits=0,creditAdmissions=0,creditWaitRejects=0;
 uint32_t shortCreditWaits=0,contendedCreditWaits=0,nonWaitableFullOffers=0;
 uint32_t earlyQuicCreditWaits=0,earlyQuicCreditDrops=0;
 uint8_t waitingPeer[6]={};
 bool waitingTcp=false;
 unsigned ordinaryLimit()const{return MaxQueued-unsigned(pairedTxPending);}
 // Ordinary writers may only offset entries occupied by a different peer.
 // Account for every outstanding aggregate member before granting a writer credit.
 unsigned peerLimit(const uint8_t *destination)const{
  const unsigned base=ordinaryLimit();
  if(!sharedBsd || (destination[0]&1) || txCount+1<base)return base;
  unsigned other=0;
  for(unsigned i=0;i<txCount && other<OtherPeerCapacity;++i){
   const auto *queued=tx[(txHead+i)%QueueCapacity].bytes;
   if(!(queued[0]&1) && memcmp(queued,destination,6))++other;
  }
  return base+other;
 }
 unsigned admissionLimit(const uint8_t *eth,size_t n)const{
  if(!waitingPorts)return peerLimit(eth);
  // Keep later payload behind the sleeping writer. Pure TCP feedback and
  // connection teardown can still use any unreserved credit.
  const bool sameTransport=waitingTcp?
   (n>=74 && eth[20]==6 && !(eth[67]&7) && 54u+4u*(eth[66]>>4)<n):
   (n>=62 && eth[20]==17);
  if(sameTransport && !memcmp(eth,waitingPeer,6) &&
     ((uint32_t(dataBe16(eth+54))<<16)|dataBe16(eth+56))==waitingPorts)return 0;
  return peerLimit(eth)-1;
 }
 static bool udpWriterPacket(const uint8_t *eth,size_t n){
  return n>=62 && !(eth[0]&1) && eth[20]==17 && dataBe16(eth+58)==n-54 &&
         dataBe16(eth+54) && dataBe16(eth+56) && dataBe16(eth+60) &&
         dataBe16(eth+54)!=5353 && dataBe16(eth+56)!=5353;
 }
 // Only the socket already occupying UDP queue space may wait on that flow's credit.
 bool hasQueuedUdpFlow(const uint8_t *eth,size_t n,uint64_t now,size_t minimumLength=62)const{
  if(!udpWriterPacket(eth,n))return false;
  for(unsigned remaining=txCount;remaining;--remaining){
   const auto &p=tx[(txHead+remaining-1)%QueueCapacity];
   if(p.length>=minimumLength && udpWriterPacket(p.bytes,p.length) && !memcmp(p.bytes,eth,6) &&
      !memcmp(p.bytes+54,eth+54,4) && queuedPacketCurrent(p,now))return true;
  }
  return false;
 }
 // Keep socket sequence evidence for short writes and full-queue refusals.
 // Ordinary file segments would overwrite the terminal write between samples.
 struct TcpOfferRecord {
  uint64_t at;
  uint32_t seq;
  uint16_t sourcePort,payload;
  uint8_t peer[6],flags,full;
 };
 static_assert(sizeof(TcpOfferRecord)==24,"TCP offer trace layout");
 static constexpr unsigned TcpOfferCapacity=16;
 TcpOfferRecord tcpOffers[TcpOfferCapacity]={};
 uint32_t tcpOfferTotal=0;
 void traceTcpOffer(const uint8_t *eth,size_t n,uint64_t now,bool full){
  if(!sharedBsd || n<74 || eth[20]!=6 || dataBe16(eth+56)!=8770 ||
     (eth[0]&1) || dataBe16(eth+18)!=n-54)return;
  const size_t header=(eth[66]>>4)*4u;
  if(header<20 || header>n-54)return;
  const size_t payload=n-54-header;
  if(!payload || (!full && payload>=128))return;
  auto &r=tcpOffers[tcpOfferTotal++%TcpOfferCapacity];
  r.at=now;r.seq=(uint32_t(dataBe16(eth+58))<<16)|dataBe16(eth+60);
  r.sourcePort=dataBe16(eth+54);r.payload=uint16_t(payload);
  memcpy(r.peer,eth,6);r.flags=eth[67];r.full=full;
 }
 // A timed-out writer can otherwise lose the same TCP sequence on each retry.
 // Borrow at most 16 idle slots for an established upload. Leave 48 for
 // competing peers and preserve the return slot for every in-flight MPDU.
 static constexpr unsigned TcpSpill=16;
 uint32_t tcpSpillAdmissions=0;
 bool offer(const uint8_t *eth,size_t n,uint64_t now,bool sparseQuic=false,uint32_t uploadModel=0,bool tcpTimeout=false){
  ++offered;
  if(!open||closed||now<startNs||now>=endNs||!acceptsTx(eth,n)){++rejected;return false;}
  unsigned offerLimit=admissionLimit(eth,n);
  if(sharedBsd && txCount>=offerLimit){
   discardExpiredTx(now,true);
   offerLimit=admissionLimit(eth,n);
  }
  if(replaceQueuedTcpControl(eth,n,now)){fullScanAt=0;return true;}
  const bool response=dnsResponse(eth,n);
  const bool dns=n>=74&&eth[20]==17&&dataBe16(eth+54)==5353&&dataBe16(eth+56)==5353;
  uint8_t id=0;
  if(traceCount<24){
   auto &r=trace[traceCount++];id=uint8_t(traceCount);
   r.dnsBytes=dns?uint16_t(n-62):0;r.checksum=dns?dataBe16(eth+60):0;r.response=dns&&response;r.state=Queued;
  }else ++traceOverflow;
  // A discovery packet for another peer can raise peerLimit and sit at
  // the tail. It must not cancel the waiting upload's remaining reserve.
  bool spill=false;
  if(tcpTimeout && !waitingPorts && txCount>=offerLimit && txCount<ordinaryLimit()+TcpSpill &&
     sharedBsd && n>=74 && eth[20]==6 && dataBe16(eth+56)==8770){
   for(unsigned i=txCount;i;--i){
    const auto &tail=tx[(txHead+i-1)%QueueCapacity];
    if(memcmp(tail.bytes,eth,6))continue;
    if(tail.length>=74 && tail.bytes[20]==6 && !memcmp(tail.bytes+54,eth+54,4) && queuedPacketCurrent(tail,now)){
     ++tcpSpillAdmissions;offerLimit=txCount+1;spill=true;
    }
    break;
   }
  }
  traceTcpOffer(eth,n,now,txCount>=offerLimit);
  if(txCount>=offerLimit){
   if(n>=74 && eth[20]==6 && dataBe16(eth+54)==8770 && eth[67]==16 && 54u+4u*(eth[66]>>4)==n)++fullFeedback;
   ++fullOffers;state(id,QueueFullAtOffer);++rejected;return false;}
  if(txCount>=ordinaryLimit() && !spill)++mixedAdmissions;
  fullScanAt=0;
  const auto slot=(txHead+txCount)%QueueCapacity;queueRecords[slot]=id;
  auto &p=tx[slot];memcpy(p.bytes,eth,n);p.length=n;p.at=now;p.model=uploadModel;p.softwareRetries=0;p.windowRetry=false;p.sparseQuic=sparseQuic;++txCount;return true;
 }
 // A pre-DMA window miss returns the original copy, including its enqueue time.
 bool deferWindowTx(const Packet &packet,uint8_t id,uint64_t now){
  if(!queuedPacketCurrent(packet,now)||txCount==QueueCapacity)return false;
  txHead=(txHead+QueueCapacity-1)%QueueCapacity;
  fullScanAt=0;tx[txHead]=packet;queueRecords[txHead]=id;++txCount;state(id,Queued);return true;
 }
 // Reinsert a failed frame at the head so the next AWDL window preserves flow order.
 bool retryFront(const uint8_t *eth,size_t n,uint8_t retries,uint8_t id,uint64_t now,uint64_t offered=0,bool sparseQuic=false,uint32_t uploadModel=0,bool retiredTail=false){
  if(!open||closed||now>=endNs||!eth||n<54||n>kEtherDataMax||retries>=MaxSoftwareRetries||txCount==QueueCapacity)return false;
  const auto queuedAt=sharedBsd && !(eth[0]&1) && offered?offered:now;
  const auto life=queuedLifetime(eth,queuedAt,sparseQuic,uploadModel);
  if(!life||now<queuedAt||now-queuedAt>life){recordExpiry(eth,n,retries,queuedAt,now,Retry,sparseQuic);return false;}
  const auto slot=(txHead+QueueCapacity-1)%QueueCapacity;auto &p=tx[slot];
  memcpy(p.bytes,eth,n);p.length=n;p.at=queuedAt;p.model=uploadModel;p.sparseQuic=sparseQuic;p.softwareRetries=uint8_t(retries+1);
  // Only the first verified END retry can rejoin the current peer's aggregate.
  p.windowRetry=retiredTail && !retries;
  fullScanAt=0;queueRecords[slot]=id;txHead=slot;++txCount;++peerSoftwareRetries;state(id,Queued);return true;
 }
 // A confirmed outgoing file can wait for schedule reacquisition while its
 // registered peer is still active. A retry inherits both the epoch and age.
 uint64_t queuedLifetime(const uint8_t *destination,uint64_t offered,bool sparseQuic,uint32_t uploadModel)const{
  if(!uploadModel)return txLifetimeNs(sparseQuic);
  const int index=peerIndex(destination);
  if(!sharedBsd || index<0)return 0;
  const auto &peer=peers[index];
  if(!peer.prepared || !peer.published || peer.retiring || peer.key.epoch!=uploadModel ||
     peer.key.generation!=generation)return 0;
  if(!peer.lastUnicastNs)return QueuedLifetimeNs;
  if(peer.lastUnicastNs>=offered)return TransferFlowLifetimeNs;
  const auto age=offered-peer.lastUnicastNs;
  if(age>=TransferFlowLifetimeNs-QueuedLifetimeNs)return QueuedLifetimeNs;
  return TransferFlowLifetimeNs-age;
 }
 // Remove stale heads before choosing a DMA owner or a peer window.
 bool queuedPacketCurrent(const Packet &packet,uint64_t now)const{
  if(!open||closed||now<startNs||now<packet.at||now>=endNs)return false;
  const auto life=queuedLifetime(packet.bytes,packet.at,packet.sparseQuic,packet.model);
  return life && now-packet.at<=life;
 }
 void discardExpiredTx(uint64_t now,bool compact=false){
  while(txCount){const auto &p=tx[txHead];
   if(queuedPacketCurrent(p,now))break;
   state(queueRecords[txHead],Expired);++rejected;recordExpiry(p.bytes,p.length,p.softwareRetries,p.at,now,QueueHead,p.sparseQuic);txHead=(txHead+1)%QueueCapacity;--txCount;
  }
  // A sleeping writer reserves one ordinary slot from other producers.
  if(!compact || txCount<ordinaryLimit()-unsigned(waitingPorts!=0))return;
  // Coalesced control packets and retries can leave a fresh head ahead of stale entries.
  // Repeated full-queue offers cannot expire another packet before the
  // earliest live deadline. Enqueue, replacement and requeue invalidate it.
  if(fullScanAt && now>=fullScanAt && now<=fullFreshThrough){++fullScanSkips;return;}
  ++fullScans;fullScanAt=now;fullFreshThrough=endNs-1;
  unsigned kept=0;
  for(unsigned i=0;i<txCount;++i){
   const auto from=(txHead+i)%QueueCapacity;
   if(!queuedPacketCurrent(tx[from],now)){state(queueRecords[from],Expired);++rejected;const auto &p=tx[from];recordExpiry(p.bytes,p.length,p.softwareRetries,p.at,now,QueueCompaction,p.sparseQuic);continue;}
   const auto &p=tx[from];
   const auto life=queuedLifetime(p.bytes,p.at,p.sparseQuic,p.model);
   if(tx[from].at<fullFreshThrough && life<fullFreshThrough-tx[from].at)fullFreshThrough=tx[from].at+life;
   if(kept!=i){
    const auto to=(txHead+kept)%QueueCapacity;
    tx[to]=tx[from];queueRecords[to]=queueRecords[from];
   }
   ++kept;
  }
  txCount=kept;
 }
 bool takeTx(uint64_t now,Packet &out,bool replyOnly=false,uint8_t *record=nullptr){
  while(txCount){
   discardExpiredTx(now);if(!txCount)break;auto &p=tx[txHead];
   const auto id=queueRecords[txHead];txHead=(txHead+1)%QueueCapacity;--txCount;
   if(replyOnly&&!dnsResponse(p.bytes,p.length)){state(id,NoCredit);++rejected;continue;}
   out=p;if(record)*record=id;return true;}
  return false;
 }
 // Remove the selected destination's oldest packet without rotating the other flows.
 bool takeWindowTx(unsigned offset,uint64_t now,Packet &out,uint8_t &id){
  if(!open||closed||now<startNs||now>=endNs||offset>=txCount)return false;
  if(!queuedPacketCurrent(tx[(txHead+offset)%QueueCapacity],now))return false;
  removeWindowTx(offset,out,id);return true;
 }
 // The caller holds the command gate from selection through descriptor publication.
 void removeWindowTx(unsigned offset,Packet &out,uint8_t &id){
  const unsigned selected=(txHead+offset)%QueueCapacity;
  out=tx[selected];id=queueRecords[selected];
  // Move the shorter side. Only copy the live bytes of small feedback packets.
  const auto move=[&](unsigned to,unsigned from){
   auto &dst=tx[to];const auto &src=tx[from];
   memcpy(dst.bytes,src.bytes,src.length);
   dst.length=src.length;dst.at=src.at;dst.model=src.model;
   dst.softwareRetries=src.softwareRetries;dst.sparseQuic=src.sparseQuic;dst.windowRetry=src.windowRetry;
   queueRecords[to]=queueRecords[from];
  };
  if(offset)++nonHeadRemovals;
  if(offset<=txCount-1-offset){
   for(unsigned i=offset;i>0;--i)move((txHead+i)%QueueCapacity,(txHead+i-1)%QueueCapacity);
   txHead=(txHead+1)%QueueCapacity;
  }else{
   for(unsigned i=offset;i+1<txCount;++i)move((txHead+i)%QueueCapacity,(txHead+i+1)%QueueCapacity);
  }
  --txCount;
 }
 bool receive(const uint8_t *frame,size_t n,uint64_t now,uint32_t model,bool peerFresh,const RawRxMetadata *meta=nullptr){
  if(!open||closed||now<startNs||now>=endNs||!frame||n<80)return false;
  const bool addressedLocal=!memcmp(frame+4,local,6);
  if(addressedLocal)++rxAddressedLocal;else if(frame[4]&1)++rxAddressedGroup;else ++rxAddressedForeign;
  if(!model || (!peerFresh && !(sharedBsd && addressedLocal && meta && meta->channel))){count(StalePeer);return false;}
  Packet packet;uint16_t seq=0;
  const auto decode=decodeData(frame,n,local,frame+10,packet.bytes,sizeof(packet.bytes),packet.length,seq,true);
  if(!peerFresh){
   expireEarlyOpen(model,meta->channel,now);
   if(!earlyOpen.packet.length && decode==DataError::Ok && registeredOpen(packet)){
    packet.at=now;packet.model=model;earlyOpen.packet=packet;
    earlyOpen.sequence=seq;earlyOpen.gp2=meta->gp2;earlyOpen.channel=meta->channel;++earlyHeld;
   }else count(StalePeer);
   return false;
  }
  if(unsigned(decode)<8)++rxDecodeReasons[unsigned(decode)];
  if(decode!=DataError::Ok){
   if(addressedLocal&&rxLocalRejectCount<8){
    const uint16_t fc=dataLe16(frame),qos=(fc&0x80)?dataLe16(frame+24):0;
    rxLocalReject[rxLocalRejectCount++]=uint64_t(fc)|(uint64_t(qos)<<16)|(uint64_t(unsigned(decode))<<32)|(uint64_t(n)<<40);
   }
   count(Envelope);return false;
  }
  const bool queued=acceptDecodedRx(packet,seq,now,model);
  const auto &held=earlyOpen.packet;
  if(queued && held.length && packet.bytes[20]==held.bytes[20] && !memcmp(held.bytes+6,packet.bytes+6,6) &&
     packet.length>=74 && !memcmp(held.bytes+54,packet.bytes+54,4) && registeredOpen(packet))
   earlyOpen.packet.length=0;
  return queued;
 }
 // A data frame cannot create its own sync evidence. Wait for a later advertisement
 // from this peer and its published registration before running normal RX admission.
 bool releaseEarlyOpen(PeerTable &table,uint32_t model,uint8_t channel,uint64_t now){
  expireEarlyOpen(model,channel,now);
  auto &p=earlyOpen.packet;
  if(!p.length || !open || closed || !sharedBsd || now>=endNs || rxCount>=rxLimit())return false;
  const int i=peerIndex(p.bytes+6);
  if(i<0 || !peers[i].prepared || !peers[i].published || peers[i].retiring ||
     peers[i].key.generation!=generation || peers[i].key.epoch!=model)return false;
  const auto *peer=peerTableFind(table,p.bytes+6);
  if(!peer || !peer->hasSync || !peer->hasChannels ||
     uint32_t(peer->syncReceivedGp2-earlyOpen.gp2)>RxLifetimeNs/1000)return false;
  bool visits=false;
  for(unsigned k=0;k<peer->channels.count;++k)visits|=peer->channels.entries[k].channel==channel;
  if(!visits || !registeredOpen(p))return false;
  const auto at=p.at;
  const bool accepted=acceptDecodedRx(p,earlyOpen.sequence,now,model);
  p.length=0;
  if(accepted){rx[(rxHead+rxCount-1)%RxCapacity].at=at;++earlyReleased;}
  return accepted;
 }
 bool acceptDecodedRx(Packet &packet,uint16_t seq,uint64_t now,uint32_t model){
  observeLocalTransport(packet.bytes,packet.length);
  const bool unicast=localUnicast(packet.bytes,packet.length,false);
  if(!mdnsMulticastPayload(packet.bytes,packet.bytes+14,packet.length-14,true)&&!unicast){count(Mdns);return false;}
  int peerSlot=unicast?peerIndex(packet.bytes+6):-1;
  if(unicast&&peerSlot>=0&&(peers[peerSlot].retiring||!peerPacket(packet.bytes,packet.length,false)||peers[peerSlot].key.epoch!=model)){count(StalePeer);return false;}
  if(unicast&&peerSlot<0){for(unsigned i=0;i<peerCapacity();++i)if(!peers[i].key.valid()){peerSlot=int(i);break;}
   if(peerSlot<0){count(StalePeer);return false;}}
  if(modelEpoch!=model){modelEpoch=model;rxCount=rxHead=0;for(auto &s:seen)s=Seen();}
  if(rxCount>=rxLimit()){count(QueueFull);return false;}
  Seen *history=nullptr;for(auto &s:seen)if(s.valid&&!memcmp(s.mac,packet.bytes+6,6)){history=&s;break;}
  if(!history)for(auto &s:seen)if(!s.valid){history=&s;break;}
  // A multicast-only sender can disappear without ever owning a peer registration.
  if(!history && sharedBsd)for(auto &s:seen)if(peerIndex(s.mac)<0){s={};history=&s;break;}
  if(history){
   if(!history->accept(seq,!unicast,removeDuplicatesRx)){count(Sequence);return false;}
   memcpy(history->mac,packet.bytes+6,6);history->valid=true;
  }else if(!sharedBsd || removeDuplicatesRx){count(HistoryFull);return false;}
  if(unicast&&!peers[peerSlot].key.valid()){
   auto &key=peers[peerSlot].key;memcpy(key.mac,packet.bytes+6,6);memcpy(key.ip,packet.bytes+22,16);
   key.generation=generation;key.epoch=model;
  }
  if(unicast){sharedUnicastObserved(packet.bytes+6,model,now);notePeerHandshake(packet.bytes,packet.length,true,now);}
  packet.at=now;packet.model=model;rx[(rxHead+rxCount)%RxCapacity]=packet;++rxCount;++received;
  if(rxCount>rxHighWater)rxHighWater=rxCount;
  return true;
 }
 void rotateTx(){
  if(txCount<2)return;
  uint8_t blocked[6];memcpy(blocked,tx[txHead].bytes,6);
  // Move other destinations ahead without reversing packets for either peer.
  // In particular, a closed window must not reorder one TCP stream's ACKs.
  for(unsigned i=0;i<txCount;++i){
   unsigned j=i;while(j<txCount&&!memcmp(tx[(txHead+j)%QueueCapacity].bytes,blocked,6))++j;
   if(j==txCount)break;
   if(j==i)continue;
   const auto packet=tx[(txHead+j)%QueueCapacity];const auto record=queueRecords[(txHead+j)%QueueCapacity];
   for(unsigned k=j;k>i;--k){tx[(txHead+k)%QueueCapacity]=tx[(txHead+k-1)%QueueCapacity];queueRecords[(txHead+k)%QueueCapacity]=queueRecords[(txHead+k-1)%QueueCapacity];}
   tx[(txHead+i)%QueueCapacity]=packet;queueRecords[(txHead+i)%QueueCapacity]=record;
  }
 }
 bool takeRx(uint64_t now,uint32_t model,Packet &out){
  unsigned remaining=rxCount;
  while(remaining--&&rxCount){auto &p=rx[rxHead];const bool fresh=open&&!closed&&now>=startNs&&now<endNs&&now>=p.at&&now-p.at<=RxLifetimeNs&&p.model==model;
   const int i=fresh&&!(p.bytes[0]&1)?peerIndex(p.bytes+6):-1;
   if(fresh&&!(p.bytes[0]&1)&&(i<0||!peers[i].prepared||!peers[i].published)){
    const auto held=p;rxHead=(rxHead+1)%RxCapacity;rx[(rxHead+rxCount-1)%RxCapacity]=held;continue;
   }
   rxHead=(rxHead+1)%RxCapacity;--rxCount;
   if(fresh){
    if(sharedBsd && i>=0 && now-p.at>maxPeerRxQueueNs)maxPeerRxQueueNs=now-p.at;
    out=p;return true;
   }}
  return false;
 }
 // Local advertised 16-EAW clock; shared multicast visits 0/10, 16 TU guards.
 // The host/GP2 residual is bounded by the caller; guard includes 2 ms uncertainty.
 static bool window(uint32_t elapsedUs,uint64_t now,uint64_t end,uint64_t &close){
  const uint32_t period=NativeSyncProfile::periodUs,slot=(elapsedUs/period)%16,phase=elapsedUs%period;
  constexpr uint32_t guard=16*1024+2048,lifetime=2000;
  if((slot!=0&&slot!=10)||phase<guard||phase+lifetime>=period-guard||end<=now)return false;
  const uint64_t remaining=uint64_t(period-guard-phase)*1000;
  close=remaining<end-now?now+remaining:end;return close>now&&close-now>uint64_t(lifetime)*1000;
 }
};
}
