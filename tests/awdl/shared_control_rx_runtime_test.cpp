#include <cassert>
#include <cstring>
#include <cstdio>
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "coexistence-native-abi.hpp"
#pragma clang diagnostic pop
#include "ListenerContextTrace.hpp"
#include "ListenerRxObservation.hpp"
#include "SharedNativeDiscovery.hpp"
#include "MccChannelProfile.hpp"
namespace ItlIbss {struct ExperimentObservation {enum {MccChubCount}; uint64_t get(int)const{return 4;}};}
static uint64_t itlAwdlRocNowNs(){return 1000000000ULL;}
struct ItlIwm {
 bool awdlProbeEnabled=true,dmaDetaching=false;
 struct {bool ownsRadio=false;}awdlIbssExclusive;
 struct Loop {bool gated=true;bool inGate(){return gated;}}loop;
 Loop *getMainWorkLoop(){return &loop;}
 struct Gate {void commandWakeup(void*,bool){}}gate;Gate *getMainCommandGate(){return &gate;}
 struct {bool ready=true;bool initialInventoryReady(){return ready;}int view(){return 0;}}awdlCoexistResources;
 struct {bool owned=true,valid=true,homeValid=true;
  bool owns(const ItlP2p::SharedMacResources::Ticket &){return owned;}
  bool current(const ItlP2p::SharedMacResources::Ticket &,int,uint32_t,uint64_t){return valid;}
  bool homeReceive(const ItlP2p::SharedMacResources::Ticket &t,int,uint32_t g,uint64_t d,unsigned ch,unsigned idx){return homeValid&&valid&&t.role==6&&g==5&&d==6&&ch==36&&idx==0;}
 }awdlSharedMacResources;
 struct {uint32_t sc_generation=5;}com;uint64_t dmaEpoch=6;
 struct {ItlIbss::ExperimentObservation ibss;} counters,*awdlProbeCounters=&counters;
 uint64_t awdl149BeaconDma=0,awdl149BeaconChub=0;
 uint32_t awdl149BeaconGeneration=0;
 ItlP2p::ListenerContextTrace awdlListenerContextTrace;ItlP2p::ListenerRxObservation awdlListenerRx;
 ItlAwdl::SharedNativeDiscovery awdlSharedNative;
 bool nativeCurrent=false,scanning=false;unsigned feeds=0;
 bool awdlSharedNativeCurrent(bool retain=false){return nativeCurrent&&(!scanning||retain);}
 void awdlFeedSharedPeer(const void*,const ItlAwdl::RawRxMetadata&){++feeds;}
 void awdlSharedNativeOrdered(const void*,size_t,const ItlAwdl::RawRxMetadata&,uint32_t=0){}
 void awdlSharedNativeReceive(const void*,size_t,const ItlAwdl::RawRxMetadata&){}
 bool awdlListenerRxWire(const void *,size_t);
};
struct PendingTx {ItlIwm *hal=nullptr;ItlP2p::SharedManagementTx evidence;ItlP2p::SharedMacResources::Ticket ticket;bool valid=true;bool current(){return valid;}};
static PendingTx *itlSharedManagementTx=nullptr;
#include "shared-control-rx-method.inc"
static void exercise(uint32_t role,bool requireReceive=true){
 const uint8_t own[6]={2,0,0,0,0,1},peer[6]={2,0,0,0,0,2};
 ItlIwm h;auto &t=h.awdlListenerContextTrace.state.ticket;t.serial=1;t.generation=5;t.dmaEpoch=6;t.mac=1;t.phy=1;t.role=role;t.separate=true;
 auto &c=h.awdlListenerContextTrace.control;assert(c.open(t,own,itlAwdlRocNowNs()));h.awdlListenerRx.reset(5,6);h.awdlListenerRx.prepare(10,own);
 ItlAwdl::SelfControlInput in;memcpy(in.source,peer,6);in.subtype=3;in.generation=in.currentGeneration=5;
 in.epochGp2=in.nowGp2=100000;in.epochHostNs=in.nowHostNs=itlAwdlRocNowNs();in.leaseEndNs=in.nowHostNs+9000000000ULL;in.selfMetric=600;
 uint8_t wire[48+ItlAwdl::kLinkIdentityLength]={};size_t bytes=0;assert(ItlAwdl::buildLinkIdentity(in,wire+48,sizeof(wire)-48,bytes));
 wire[0]=uint8_t(bytes);wire[1]=uint8_t(bytes>>8);wire[7]=0x11;wire[12]=3;wire[34]=6;wire[35]=0;
 for(unsigned n=0;n<4;++n)wire[36+n]=uint8_t(100000u>>(8*n));
 assert(h.awdlListenerRxWire(wire,sizeof(wire)) && c.observed==1); // Actual API46 zero mask, MAC1/PHY1.
 PendingTx pending;pending.hal=&h;pending.ticket=t;pending.evidence.owner.pending=true;pending.evidence.residencyReceiveRequired=requireReceive;
 auto &events=h.awdlListenerContextTrace.residency;assert(events.reset(t));
 assert(events.beginAdd(t,1,1,role==6));auto &e=events.events[0];e.uid=10;e.uidKnown=1;e.phase=ItlP2p::ListenerTimeEvent::Running;e.starts=1;e.startGp2=100000;e.startNs=1;if(role==6){e.fragmentSerial=1;e.fragmentOpen=1;e.fragmentStartGp2=100000;e.fragmentStartNs=1;}
 itlSharedManagementTx=&pending;
 if(role==6){assert(h.awdlListenerRxWire(wire,sizeof(wire)));assert(e.witnesses==1 && pending.evidence.txRxCount==(requireReceive?0u:1u));}
 assert(h.awdlListenerRxWire(wire,sizeof(wire)));assert(pending.evidence.txRxCount==1u+(role==6&&!requireReceive) && pending.evidence.txRxChannel==6 && pending.evidence.txRxIndex==17);
 wire[12]=0;h.awdlListenerRxWire(wire,sizeof(wire));assert(pending.evidence.txRxCount==1u+(role==6&&!requireReceive));wire[12]=3;
 itlSharedManagementTx=nullptr;c.observed=1;
 const auto witnesses=e.witnesses;assert(witnesses==(role==6?2u:0u));
 if(role==6)assert(events.mayTransmit(t,100001));
 const uint8_t foreign[]={0,1,0x10,0x12,0x21,0x31};
 for(auto index:foreign){wire[7]=index;wire[35]=2;assert(h.awdlListenerRxWire(wire,sizeof(wire)));assert(c.observed==1);}
 wire[7]=0x11;wire[35]=0;wire[34]=165;assert(h.awdlListenerRxWire(wire,sizeof(wire)) && c.observed==1);wire[34]=6;
 h.awdlSharedMacResources.valid=false;assert(h.awdlListenerRxWire(wire,sizeof(wire)) && c.observed==1);h.awdlSharedMacResources.valid=true;
 ++h.dmaEpoch;assert(h.awdlListenerRxWire(wire,sizeof(wire)) && c.observed==1);--h.dmaEpoch;
 ++h.com.sc_generation;assert(h.awdlListenerRxWire(wire,sizeof(wire)) && c.observed==1);--h.com.sc_generation;
 h.awdlSharedMacResources.owned=false;assert(!h.awdlListenerRxWire(wire,sizeof(wire)) && c.observed==1);h.awdlSharedMacResources.owned=true;
 wire[12]=0;assert(!h.awdlListenerRxWire(wire,sizeof(wire)) && c.observed==1);wire[12]=3;
 h.loop.gated=false;assert(!h.awdlListenerRxWire(wire,sizeof(wire)) && c.observed==1);h.loop.gated=true;
 h.dmaDetaching=true;assert(!h.awdlListenerRxWire(wire,sizeof(wire)) && c.observed==1);h.dmaDetaching=false;
 assert(e.witnesses==witnesses);
 c.close();assert(h.awdlListenerRxWire(wire,sizeof(wire)) && c.observed==1 && e.witnesses==witnesses);
 e.phase=ItlP2p::ListenerTimeEvent::Ended;assert(!events.mayTransmit(t,100001));
 puts("PASS actual RX runtime: zero-mask MAC1/PHY1 admission, foreign MAC/PHY despite nonzero mask refusal, channel/ownership/epoch/CRC/gate/detach/closed-session guards");
}

static void homeSync(){
 const uint8_t own[6]={2,0,0,0,0,1},peer[6]={2,0,0,0,0,2};ItlIwm h;
 auto &t=h.awdlListenerContextTrace.state.ticket;t.serial=1;t.generation=5;t.dmaEpoch=6;t.mac=1;t.phy=1;t.homePhy=0;t.role=6;t.separate=true;
 auto &c=h.awdlListenerContextTrace.control;assert(c.open(t,own,itlAwdlRocNowNs()));h.awdlListenerRx.reset(5,6);h.awdlListenerRx.prepare(11,own);
 ItlAwdl::SelfControlInput in;memcpy(in.source,peer,6);in.subtype=3;in.generation=in.currentGeneration=5;in.epochGp2=in.nowGp2=100000;
 in.epochHostNs=in.nowHostNs=itlAwdlRocNowNs();in.leaseEndNs=in.nowHostNs+9000000000ULL;in.selfMetric=600;
 uint8_t wire[48+ItlAwdl::kLinkIdentityLength]={};size_t n=0;assert(ItlAwdl::buildLinkIdentity(in,wire+48,sizeof(wire)-48,n));
 wire[0]=uint8_t(n);wire[1]=uint8_t(n>>8);wire[12]=3;wire[34]=36;for(unsigned i=0;i<4;++i)wire[36+i]=uint8_t(100000u>>(8*i));
 auto &l=h.awdlListenerContextTrace.residency;assert(l.reset(t)&&l.beginAdd(t,1,1,true));l.thread=0;auto &e=l.events[0];e.uid=42;e.uidKnown=1;e.phase=ItlP2p::ListenerTimeEvent::Running;e.starts=1;e.startGp2=99999;e.startNs=1;e.fragmentSerial=1;e.fragmentOpen=1;e.fragmentStartGp2=99999;e.fragmentStartNs=1;
 wire[48+30]=0;assert(h.awdlListenerRxWire(wire,sizeof(wire))&&c.observed==0);wire[48+30]=3;
 assert(h.awdlListenerRxWire(wire,sizeof(wire))&&c.homeMifAccepted==1&&c.observed==1);assert(!e.witnesses&&!l.mayTransmit(t,100001));
 ItlAwdl::FixedControlView v;assert(c.model.view(5,100000,itlAwdlRocNowNs(),v)&&!memcmp(v.source,peer,6));
 assert(!c.model.view(5,103000,itlAwdlRocNowNs(),v));assert(!c.model.view(5,600001,itlAwdlRocNowNs()+500001000ULL,v));
 assert(c.mifReceipts[0].channel==36&&c.mifReceipts[0].copied==n&&!memcmp(c.mifReceipts[0].wire,wire+48,n));
 h.awdlSharedMacResources.homeValid=false;h.awdlListenerRxWire(wire,sizeof(wire));assert(c.mifRejected==1&&c.mifReceipts[2].reason==1);h.awdlSharedMacResources.homeValid=true;
 memcpy(wire+48+10,own,6);h.awdlListenerRxWire(wire,sizeof(wire));assert(c.mifRejected==2&&c.mifReceipts[2].reason==2);memcpy(wire+48+10,peer,6);
 wire[7]=0x10;h.awdlListenerRxWire(wire,sizeof(wire));assert(c.homeMifAccepted==1&&!e.witnesses);wire[7]=0;
 wire[34]=44;h.awdlListenerRxWire(wire,sizeof(wire));assert(c.homeMifAccepted==1);wire[34]=36;
 wire[12]=0;const auto rejected=c.mifRejected;assert(!h.awdlListenerRxWire(wire,sizeof(wire))&&c.mifRejected==rejected);wire[12]=3;
 wire[7]=0x11;wire[34]=6;wire[48+30]=0;wire[48+15]=3;
 assert(h.awdlListenerRxWire(wire,sizeof(wire))&&e.witnesses==1&&l.mayTransmit(t,100001));assert(c.model.view(5,100000,itlAwdlRocNowNs(),v)&&!memcmp(v.source,peer,6));
 assert(c.witness.bytes==n && c.witness.uid==42 && c.witness.fragment==1 && c.witness.gp2==100000);
 assert(!memcmp(c.witness.wire,wire+48,n));c.captureWitness(42,1,100000);
 h.nativeCurrent=true;auto &native=h.awdlSharedNative;
 native.active=true;native.endNs=itlAwdlRocNowNs()+1000000000;native.ticket=t;memcpy(native.local,own,6);
 assert(h.awdlListenerRxWire(wire,sizeof(wire))&&!h.feeds);
 native.bsdOpened=true;assert(h.awdlListenerRxWire(wire,sizeof(wire))&&h.feeds==1);
 h.scanning=true;assert(!h.awdlSharedNativeCurrent()&&h.awdlSharedNativeCurrent(true));
 assert(h.awdlListenerRxWire(wire,sizeof(wire))&&h.feeds==2);h.scanning=false;
 h.nativeCurrent=false;assert(h.awdlListenerRxWire(wire,sizeof(wire))&&h.feeds==2);h.nativeCurrent=true;
 wire[7]=0x10;assert(h.awdlListenerRxWire(wire,sizeof(wire))&&h.feeds==2);wire[7]=0x11;
 h.nativeCurrent=false;
 assert(c.submittedWitness.bytes==n && !memcmp(c.submittedWitness.wire,wire+48,n));
 ItlP2p::ListenerTimeEvent::closeFragment(e,100002,itlAwdlRocNowNs());assert(!l.mayTransmit(t,100003));
 c.close();assert(c.open(t,own,itlAwdlRocNowNs()));assert(!c.witness.bytes&&!c.submittedWitness.bytes&&!c.homeMifAccepted&&!c.mifRejected&&!c.mifReceipts[0].bytes&&!c.model.view(5,100000,itlAwdlRocNowNs(),v));
 puts("PASS home MIF is sync input only: home PSF/foreign lane refusal, raw rejection evidence, clock/stale source refusal, ROC witness required, source separation and session reset");
}
int main(){
 exercise(2);exercise(6);exercise(6,false);homeSync();
 ItlIwm h;uint8_t wire[48+44]={};auto f=wire+48;
 wire[0]=44;wire[34]=149;f[0]=0x80;memset(f+4,255,6);f[10]=f[16]=2;
 f[32]=100;f[34]=1;f[38]=1;f[39]=1;f[40]=0x0c;f[41]=3;f[42]=1;f[43]=149;
 h.awdlListenerRxWire(wire,sizeof(wire));assert(!h.awdl149BeaconGeneration);
 wire[12]=3;h.awdlListenerRxWire(wire,sizeof(wire));
 assert(h.awdl149BeaconGeneration==5 && h.awdl149BeaconDma==6 && h.awdl149BeaconChub==4);
}
