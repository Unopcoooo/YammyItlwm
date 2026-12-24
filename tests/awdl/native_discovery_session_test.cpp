#include <cassert>
#include <cstdio>
#include <vector>
#include "NativeDiscoverySession.hpp"
#include "ProtocolModel.hpp"
using namespace ItlAwdl;
const uint8_t packet[]={51,51,0,0,0,251,2,1,2,3,4,5,134,221,96,0,0,0,0,45,17,255,254,128,0,0,0,0,0,0,0,0,0,0,0,0,18,52,255,2,0,0,0,0,0,0,0,0,0,0,0,0,0,251,20,233,20,233,0,45,78,25,18,52,0,0,0,1,0,0,0,0,0,0,8,95,97,105,114,100,114,111,112,4,95,116,99,112,5,108,111,99,97,108,0,0,12,0,1};

int main(){
 const uint8_t local[]={2,1,2,3,4,5},remote[]={2,2,3,4,5,6};
 {
  NativeDiscoverySession d;assert(d.begin(1,9,5,local,1,20000000001ULL));d.open=d.sharedBsd=true;
  Peer peer={};memcpy(peer.address,remote,6);peer.hasSync=peer.hasChannels=true;
  peer.channels.count=1;peer.channels.entries[0].channel=149;peer.lastSeenGp2=42;
  assert(d.learnPeer(peer,5,3,42,149,nullptr,1000));d.peers[0].prepared=true;
  const NativePeerKey request=d.peers[0].key;
  assert(d.learnPeer(peer,5,4,42,149,nullptr,2000));
  assert(d.publicationMatches(0,9,request));
  d.sharedBsd=false;assert(!d.publicationMatches(0,9,request));d.sharedBsd=true;
  assert(!d.publicationMatches(0,10,request));
  auto replacement=request;++replacement.generation;assert(!d.publicationMatches(0,9,replacement));
  replacement=request;++replacement.mac[5];assert(!d.publicationMatches(0,9,replacement));
  d.peers[0].retiring=true;assert(!d.publicationMatches(0,9,request));d.peers[0].retiring=false;
  assert(d.retryPeerPublication(0,9,request,2000));
  const uint64_t retry=2000+uint64_t(kPeerTimeoutUs)*1000;
  assert(d.peers[0].publishRetryNs==retry && d.open && !d.closed && d.peerPublicationRetries==1 && !d.peerFailures);
  Peer other=peer;++other.address[5];
  assert(d.learnPeer(other,5,4,42,149,nullptr,3000));d.peers[1].prepared=true;
  assert(d.publicationMatches(1,9,d.peers[1].key) && !d.peers[1].publishRetryNs);
  assert(d.learnPeer(peer,5,5,42,149,nullptr,retry-1) && d.peers[0].publishRetryNs);
  assert(!d.learnPeer(peer,5,5,43+kPeerTimeoutUs,149,nullptr,retry) && d.peers[0].publishRetryNs);
  peer.lastSeenGp2=43+kPeerTimeoutUs;
  assert(d.learnPeer(peer,5,5,peer.lastSeenGp2,149,nullptr,retry) && !d.peers[0].publishRetryNs);
  assert(d.publicationMatches(0,9,request));
 }
 {
  NativeDiscoverySession d;assert(d.begin(1,1,5,local,1,2000000000));d.open=d.sharedBsd=true;
  uint8_t eth[1262]={},frame[kAwdlDataMax+10];size_t size=0;
  memcpy(eth,local,6);memcpy(eth+6,remote,6);eth[12]=0x86;eth[13]=0xdd;eth[14]=0x60;
  assert(nativePeerIpv6FromMac(remote,eth+22) && nativePeerIpv6FromMac(local,eth+38));
  eth[18]=4;eth[19]=0xb8;eth[20]=17;eth[54]=0xe0;eth[56]=0xde;eth[57]=0x42;
  eth[58]=4;eth[59]=0xb8;eth[61]=1;eth[62]=0xc0;eth[66]=1;
  RawRxMetadata meta={};meta.channel=149;meta.gp2=0xfffffff0;
  d.mifService.revision=invalidateOob();d.mifService.quicPort=0xde42;
  assert(encodeData(eth,sizeof(eth),remote,1,2,frame,sizeof(frame),size)==DataError::Ok);
  assert(!d.receive(frame,size,10,1,false,&meta) && d.earlyHeld==1 && !d.rxCount && d.peerIndex(remote)<0);
  assert(!d.receive(frame,size,20,1,false,&meta) && d.earlyOpen.packet.at==10);
  PeerTable table={};table.count=1;auto &peer=table.peers[0];memcpy(peer.address,remote,6);
  peer.hasSync=peer.hasChannels=true;peer.channels.count=1;peer.channels.entries[0].channel=149;
  peer.syncReceivedGp2=peer.lastSeenGp2=20;
  assert(d.learnPeer(peer,5,1,30,149));
  assert(!d.releaseEarlyOpen(table,1,149,100000));d.peers[0].published=d.peers[0].prepared=true;
  peer.syncReceivedGp2=meta.gp2-1;assert(!d.releaseEarlyOpen(table,1,149,100001));
  peer.syncReceivedGp2=20;assert(d.releaseEarlyOpen(table,1,149,100002));
  NativeDiscoverySession::Packet out;
  assert(d.earlyReleased==1 && d.takeRx(100003,1,out) && out.at==10 && out.length==sizeof(eth) && !memcmp(out.bytes,eth,sizeof(eth)));
  assert(!d.releaseEarlyOpen(table,1,149,100004));
  assert(!d.receive(frame,size,200000,1,false,&meta));invalidateOob();
  assert(!d.releaseEarlyOpen(table,1,149,200001));
  assert(!d.releaseEarlyOpen(table,1,149,200000+d.RxLifetimeNs) && !d.earlyOpen.packet.length && d.earlyExpired==1);
  assert(!d.receive(frame,size,600000000,1,false,&meta) && !d.earlyOpen.packet.length);
  eth[19]=20;eth[18]=0;eth[20]=6;eth[56]=0x22;eth[57]=0x42;eth[66]=0x50;eth[67]=2;
  assert(encodeData(eth,74,remote,1,2,frame,sizeof(frame),size)==DataError::Ok);
  assert(!d.receive(frame,size,600000001,1,false,&meta) && d.earlyOpen.packet.length==74);
  assert(!d.releaseEarlyOpen(table,2,149,600000002) && !d.earlyOpen.packet.length);
  assert(!d.receive(frame,size,600000003,1,false,&meta));d.close();assert(!d.earlyOpen.packet.length);
 }
 NativeDiscoverySession s;s.removeDuplicatesRx=true;NativeDiscoverySession::Packet out;
 {
  NativeDiscoverySession traced;
  uint8_t segment[220]={};segment[20]=6;segment[56]=0x22;segment[57]=0x42;
  segment[55]=7;segment[58]=0xff;segment[61]=9;segment[66]=0x50;segment[67]=0x18;
  segment[19]=47;traced.sharedBsd=true;
  traced.traceTcpOffer(segment,101,1,false);
  const auto &first=traced.tcpOffers[0];
  assert(traced.tcpOfferTotal==1 && first.payload==27 && first.seq==0xff000009u && first.sourcePort==7 && !first.full);
  segment[19]=166;traced.traceTcpOffer(segment,220,2,false);assert(traced.tcpOfferTotal==1);
  for(unsigned i=0;i<16;++i)traced.traceTcpOffer(segment,220,3+i,true);
  assert(traced.tcpOfferTotal==17 && first.full && first.payload==146 && first.at==18);
  segment[19]=20;traced.traceTcpOffer(segment,74,19,true);
  segment[19]=47;segment[66]=0xf0;traced.traceTcpOffer(segment,101,20,true);
  assert(traced.tcpOfferTotal==17);
 }
 assert(!s.begin(0,1,1,local,1,20000000001ULL));
 assert(!s.begin(1,0,1,local,1,20000000001ULL));
 assert(!s.begin(1,1,0,local,1,20000000001ULL));
 assert(!s.begin(1,1,1,local,1,20000000002ULL));
 assert(s.begin(1,1,1,local,1,20000000001ULL));
 assert(!s.begin(1,1,1,local,1,20000000001ULL));
 assert(!s.offer(packet,sizeof(packet),2));s.open=true;
 assert(!s.matches(2,1,1,2)&&!s.matches(1,2,1,2)&&!s.matches(1,1,2,2));
 for(unsigned round=0;round<80;++round){
  const unsigned count=NativeDiscoverySession::MaxQueued;
  for(unsigned i=0;i<count;++i)assert(s.offer(packet,sizeof(packet),100));
  assert(!s.offer(packet,sizeof(packet),100));
  for(unsigned i=0;i<count;++i){assert(s.takeTx(101,out));assert(!memcmp(packet,out.bytes,sizeof(packet)));++s.submitted;}
 }
 assert(s.submitted==80*NativeDiscoverySession::MaxQueued&&s.traceOverflow>0);
 assert(s.offer(packet,sizeof(packet),100));assert(s.takeTx(101,out));
 for(unsigned i=0;i<NativeDiscoverySession::MaxQueued;++i)assert(s.offer(packet,sizeof(packet),101));
 assert(s.txCount==NativeDiscoverySession::MaxQueued);
 assert(s.retryFront(out.bytes,out.length,0,0,102)&&s.txCount==NativeDiscoverySession::MaxQueued+1&&s.peerSoftwareRetries==1);
 assert(!s.offer(packet,sizeof(packet),103)&&s.txCount==s.MaxQueued+1);
 assert(s.takeTx(103,out)&&out.softwareRetries==1&&s.txCount==NativeDiscoverySession::MaxQueued);
 while(s.txCount)assert(s.takeTx(103,out));
 for(unsigned i=0;i<NativeDiscoverySession::MaxQueued;++i)assert(s.offer(packet,sizeof(packet),103));
 assert(!s.offer(packet,sizeof(packet),103));
 assert(s.retryFront(out.bytes,out.length,NativeDiscoverySession::MaxSoftwareRetries-1,0,104)&&s.txCount==NativeDiscoverySession::MaxQueued+1);
 assert(!s.retryFront(out.bytes,out.length,NativeDiscoverySession::MaxSoftwareRetries,0,105));
 assert(s.takeTx(106,out)&&out.softwareRetries==NativeDiscoverySession::MaxSoftwareRetries&&s.txCount==NativeDiscoverySession::MaxQueued);
 while(s.txCount)assert(s.takeTx(106,out));
 auto eth=std::vector<uint8_t>(packet,packet+sizeof(packet));memcpy(eth.data()+6,remote,6);
 uint8_t frame[kAwdlDataMax];size_t n=0;
 assert(encodeData(eth.data(),eth.size(),remote,0,4095,frame,sizeof(frame),n)==DataError::Ok);
 assert(!s.receive(frame,n,100,1,false));assert(!s.receive(frame,n,100,0,true));
 assert(s.receive(frame,n,100,1,true));assert(!s.receive(frame,n,100,1,true));
 assert(s.takeRx(101,1,out)&&out.length==eth.size()&&!memcmp(out.bytes,eth.data(),out.length));
 assert(encodeData(eth.data(),eth.size(),remote,1,0,frame,sizeof(frame),n)==DataError::Ok);
 assert(s.receive(frame,n,102,1,true));assert(!s.takeRx(103,2,out));
 assert(encodeData(eth.data(),eth.size(),remote,1,1,frame,sizeof(frame),n)==DataError::Ok);
 assert(s.receive(frame,n,104,1,true));assert(!s.takeRx(500000105ULL,1,out));
 assert(encodeData(eth.data(),eth.size(),remote,1,2,frame,sizeof(frame),n)==DataError::Ok);
 assert(s.receive(frame,n,104,1,true));s.close();assert(!s.takeRx(105,1,out)&&!s.offer(packet,sizeof(packet),105));
 assert(!s.receive(frame,n,105,1,true)&&!s.open&&s.closed&&!s.matches(1,1,1,105));
 assert(s.counts[s.StalePeer]==2&&s.counts[s.Sequence]==1);
 // Two unread windows plus a reorder release must survive ring wrap in order.
 static NativeDiscoverySession burst;assert(burst.begin(1,1,1,local,1,5000000000ULL));burst.open=true;assert(burst.rxLimit()==16);burst.sharedBsd=true;
 const unsigned window=kRxBaWindowCapacity;
 auto enqueue=[&](unsigned i){
  assert(encodeData(eth.data(),eth.size(),remote,i,i,frame,sizeof(frame),n)==DataError::Ok);
  return burst.receive(frame,n,100+i,1,true);
 };
 for(unsigned i=0;i<window;++i)assert(enqueue(i));
 for(unsigned i=0;i<7;++i)assert(burst.takeRx(200,1,out) && out.at==100+i);
 for(unsigned i=window;i<3*window+7;++i)assert(enqueue(i));
 assert(burst.rxCount==3*window && burst.rxHighWater==3*window && !burst.counts[burst.QueueFull]);
 assert(!enqueue(3*window+7) && burst.counts[burst.QueueFull]==1);
 for(unsigned i=7;i<3*window+7;++i)assert(burst.takeRx(300,1,out) && out.at==100+i);
 assert(enqueue(3*window+7) && burst.takeRx(301,1,out));
 NativeDiscoverySession trace;trace.observe(true,8);assert(!trace.counts[trace.RawData]);trace.open=true;
 for(unsigned i=0;i<5000;++i){trace.observe(true,0x4208);trace.observe(true,0x88);trace.observe(false,0x88,false);trace.observe(false,0xb4);}
 assert(trace.counts[trace.RawData]==10000&&trace.counts[trace.RawPlain]==5000&&trace.counts[trace.CommonPlain]==5000&&trace.counts[trace.CommonChained]==5000);
 trace.counts[trace.RawData]=UINT32_MAX;trace.observe(true,8);assert(trace.counts[trace.RawData]==UINT32_MAX);
 NativeDiscoverySession expiry;assert(expiry.begin(1,1,1,local,1,10000000000ULL));expiry.open=true;
 assert(expiry.offer(packet,sizeof(packet),2));
 assert(expiry.takeTx(2+NativeDiscoverySession::QueuedLifetimeNs/2,out));
 assert(expiry.offer(packet,sizeof(packet),2));
 assert(!expiry.takeTx(2+NativeDiscoverySession::QueuedLifetimeNs+1,out));
 const auto fresh=3+expiry.QueuedLifetimeNs;
 expiry.sharedBsd=true;expiry.txHead=expiry.QueueCapacity-2;
 for(unsigned i=0;i<expiry.MaxQueued;++i)assert(expiry.offer(packet,sizeof(packet),i%2?2:fresh));
 assert(expiry.offer(packet,sizeof(packet),fresh));
 assert(expiry.txCount==expiry.MaxQueued/2+1&&expiry.expiredTx==expiry.MaxQueued/2+1);
 const auto &lastExpiry=expiry.expiryRecords[(expiry.expiredTx-1)%expiry.ExpiryCapacity];
 assert(lastExpiry.site==expiry.QueueCompaction && lastExpiry.expiredNs==fresh && lastExpiry.offeredNs==2);
 assert(lastExpiry.protocol==17 && lastExpiry.sourcePort==5353 && lastExpiry.destinationPort==5353);
 assert(!memcmp(lastExpiry.destination,packet,6) && lastExpiry.bytes==sizeof(packet));
 while(expiry.txCount)assert(expiry.takeTx(fresh,out)&&out.at==fresh);
 // A full queue with a fresh sparse head can hide an earlier ordinary expiry.
 for(unsigned i=0;i<expiry.MaxQueued;++i)assert(expiry.offer(packet,sizeof(packet),fresh,i!=1));
 assert(!expiry.offer(packet,sizeof(packet),fresh));
 const auto scans=expiry.fullScans;
 assert(!expiry.offer(packet,sizeof(packet),fresh+expiry.QueuedLifetimeNs));
 assert(expiry.fullScans==scans && expiry.fullScanSkips==1 && expiry.fullOffers==2);
 assert(expiry.offer(packet,sizeof(packet),fresh+expiry.QueuedLifetimeNs+1));
 assert(expiry.fullScans==scans+1 && expiry.txCount==expiry.MaxQueued);
 // A sleeping writer owns one credit. Compact at the remaining writers' limit.
 while(expiry.txCount)assert(expiry.takeTx(fresh+expiry.QueuedLifetimeNs+1,out));
 const auto next=fresh+expiry.QueuedLifetimeNs+2;
 expiry.waitingPorts=1;
 for(unsigned i=0;i<expiry.ordinaryLimit()-1;++i)assert(expiry.offer(packet,sizeof(packet),next,i!=1));
 assert(!expiry.offer(packet,sizeof(packet),next));
 const auto reservedExpiry=next+expiry.QueuedLifetimeNs+1;
 assert(expiry.offer(packet,sizeof(packet),reservedExpiry));
 assert(expiry.txCount==expiry.ordinaryLimit()-1 && expiry.waitingPorts==1);
 assert(!expiry.offer(packet,sizeof(packet),reservedExpiry));
 expiry.waitingPorts=0;
 assert(expiry.offer(packet,sizeof(packet),reservedExpiry));
 // Multicast visitors without registrations cannot permanently occupy every duplicate-history slot.
 static NativeDiscoverySession visitors;
 assert(visitors.begin(1,1,1,local,1,5000000000ULL));
 visitors.open=visitors.sharedBsd=visitors.removeDuplicatesRx=true;
 for(unsigned i=0;i<visitors.PeerCapacity+2;++i){
  uint8_t sender[6];memcpy(sender,remote,6);sender[5]=uint8_t(i+10);
  memcpy(eth.data()+6,sender,6);
  assert(encodeData(eth.data(),eth.size(),sender,1,1,frame,sizeof(frame),n)==DataError::Ok);
  assert(visitors.receive(frame,n,100,1,true));
  assert(!visitors.receive(frame,n,101,1,true));
 }
 memcpy(eth.data()+6,remote,6);
 // Exhaust all microsecond phases of an advertised 16-EAW supercycle.
 unsigned windows=0;for(uint32_t us=0;us<16*NativeSyncProfile::periodUs;++us){
  uint64_t close=0;const bool allowed=NativeDiscoverySession::window(us,1000000000,21000000000ULL,close);
  const auto slot=us/NativeSyncProfile::periodUs,phase=us%NativeSyncProfile::periodUs;
  const bool expected=(slot==0||slot==10)&&phase>=18432&&phase+2000<47104;
  assert(allowed==expected);if(allowed){++windows;assert(close>1002000000&&close<=1028672000ULL);}
 }
 assert(windows==2*(47104-18432-2000));
 uint64_t close=0;assert(!NativeDiscoverySession::window(20000,1000000000,1001000000,close));
 assert(!NativeDiscoverySession::window(20000,UINT64_MAX-1000000,UINT64_MAX,close));
 NativePeerKey learned;memcpy(learned.mac,remote,6);
 assert(nativePeerIpv6FromMac(learned.mac,learned.ip));
 const uint8_t iphoneMac[6]={0x82,0x6e,0x99,0x77,0x07,0x61};
 const uint8_t iphoneIp[16]={0xfe,0x80,0,0,0,0,0,0,0x80,0x6e,0x99,0xff,0xfe,0x77,0x07,0x61};
 uint8_t derived[16];assert(nativePeerIpv6FromMac(iphoneMac,derived)&&!memcmp(derived,iphoneIp,16));
 learned.generation=2;learned.epoch=3;
 uint8_t probe[kAwdlDataMax];size_t probeLength=0;
 assert(nativePeerProbeFrame(learned,local,0,0,probe,sizeof(probe),probeLength));
 assert(probeLength==80&&(dataLe16(probe)&255)==8&&!memcmp(probe+4,remote,6)&&!memcmp(probe+10,local,6));
 Peer syncPeer={};memcpy(syncPeer.address,remote,6);syncPeer.lastSeenGp2=50;
 syncPeer.hasSync=syncPeer.hasChannels=true;syncPeer.sync.awPeriod=16;syncPeer.sync.presenceMode=4;
 syncPeer.channels.count=16;syncPeer.channels.steps=4;syncPeer.channels.fill=0xffff;
 syncPeer.channels.entries[8].channel=6;
 NativeDiscoverySession learnedSession;
 assert(learnedSession.begin(2,1,2,local,1,20000000001ULL));learnedSession.open=true;
 assert(learnedSession.learnPeer(syncPeer,2,3,100));
 assert(!learnedSession.learnPeer(syncPeer,2,3,50+kPeerTimeoutUs+1));
 assert(learnedSession.peers[0].key.valid()&&learnedSession.peers[0].key.epoch==3);
 assert(learnedSession.learnPeer(syncPeer,2,4,100)&&learnedSession.peers[0].key.epoch==4);
 // A growing SACK block may supersede a fourth queued duplicate ACK only.
 auto &q=learnedSession;q.sharedBsd=true;q.txHead=q.QueueCapacity-2;
 uint8_t ack[98]={};ack[19]=44;ack[20]=6;ack[54]=0x22;ack[55]=0x42;
 ack[66]=0xb0;ack[67]=16;memcpy(ack+74,"\x01\x01\x08\x0a",4);
 memcpy(ack+86,"\x01\x01\x05\x0a",4);ack[93]=10;
 for(unsigned i=0;i<4;++i){
  ack[97]=20+i;assert(!q.replaceQueuedTcpControl(ack,sizeof(ack),100));
  auto &p=q.tx[(q.txHead+q.txCount++)%q.QueueCapacity];
  memcpy(p.bytes,ack,sizeof(ack));p.length=sizeof(ack);p.at=100;
 }
 ack[97]=24;assert(q.replaceQueuedTcpControl(ack,sizeof(ack),101));
 assert(q.tx[(q.txHead+2)%q.QueueCapacity].bytes[97]==22);
 assert(q.tx[(q.txHead+3)%q.QueueCapacity].bytes[97]==24);
 assert(!q.replaceQueuedTcpControl(ack,sizeof(ack),102));
 ack[97]=25;ack[69]=1;assert(!q.replaceQueuedTcpControl(ack,sizeof(ack),102));
 ack[69]=0;ack[65]=11;assert(!q.replaceQueuedTcpControl(ack,sizeof(ack),102));
 {
  auto &old=q.tx[(q.txHead+3)%q.QueueCapacity];
  q.txCount=q.MaxQueued/4;q.txHead=(q.txHead+4+q.QueueCapacity-q.txCount)%q.QueueCapacity;
  old.bytes[69]=9;
  uint8_t cumulative[86];memcpy(cumulative,old.bytes,86);
  cumulative[19]=32;cumulative[66]=0x80;cumulative[65]=23;
  assert(!q.replaceQueuedTcpControl(cumulative,86,103));
  cumulative[65]=24;cumulative[69]=0;assert(!q.replaceQueuedTcpControl(cumulative,86,103));
  cumulative[69]=4;assert(q.replaceQueuedTcpControl(cumulative,86,103));
  assert(q.foldedFeedback==1 && old.length==86 && old.bytes[65]==24);
  cumulative[65]=32;cumulative[69]=7;assert(q.replaceQueuedTcpControl(cumulative,86,104));
  assert(q.foldedFeedback==2 && !q.replaceQueuedTcpControl(cumulative,86,105));
 }
 puts("PASS discovery lease/identity/generation, bounded copy/backpressure/budget, live RX/duplicate/sequence wrap/model reset/expiry, all 1048576 slot phases and stop admission");
 puts("PASS sync-advertisement peer learning and deterministic link-local probe frame");
}
