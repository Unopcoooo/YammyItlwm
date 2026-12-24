#include <cassert>
#include <cstring>
#include <initializer_list>
#include "coexistence-native-abi.hpp"
#include "SharedNativeDiscovery.hpp"
#include "NativeSearchOwner.hpp"
#include "ListenerContextTrace.hpp"
struct OSObject {};
static bool roleAllowed=false;
static bool ItlNativeControlRoleAllowed(OSObject*,OSObject*,uint64_t,bool){return roleAllowed;}
static uint64_t nowNs=1000000000ULL;
static uint64_t itlAwdlRocNowNs(){return nowNs;}
namespace ItlAwdl {
struct {
 OSObject *owner=nullptr;uint8_t registeredLocal[6]={};bool releasePending=false,nativeSession=false;
 struct {bool enabled=false,clear=true;bool empty()const{return clear;}}tx;
 struct {bool pending=false;}hardware;
}gDataPort;
}
struct ItlIwm {
 struct Loop {bool gated=true;bool inGate(){return gated;}}loop;
 Loop *getMainWorkLoop(){return &loop;}
 OSObject controller;OSObject *getController(){return &controller;}
 bool dmaDetaching=false;struct {bool ownsRadio=false;}awdlIbssExclusive;
 struct {uint32_t sc_generation=5,sc_flags=0;}com;uint64_t dmaEpoch=6;
 ItlAwdl::SharedNativeDiscovery awdlSharedNative;ItlAwdl::NativeSearchOwner awdlNativeSearch;
 ItlP2p::ListenerContextTrace awdlListenerContextTrace;
 struct {int view(){return 0;}}awdlCoexistResources;
 struct {bool ready=true;bool current(const ItlP2p::SharedMacResources::Ticket&,int,uint32_t,uint64_t){return ready;}}awdlSharedMacResources;
 struct {bool present=true;unsigned queue=2;bool confirmedPresent(const ItlP2p::SharedMacResources::Ticket&){return present;}unsigned queueEvidence(){return queue;}}awdlListenerStation;
 bool awdlSharedNativeCurrent(bool retainDuringScan=false);bool awdlSharedNativeRoleReady(bool confirmed=false,bool retainDuringScan=false);
};
#include "shared-native-current-methods.inc"
int main(){
 OSObject owner,foreign;auto &p=ItlAwdl::gDataPort;p.owner=&owner;p.registeredLocal[0]=2;p.registeredLocal[5]=1;
 ItlIwm h;auto &n=h.awdlSharedNative;ItlP2p::SharedMacResources::Ticket t;
 t.serial=1;t.generation=5;t.dmaEpoch=6;t.role=6;t.mac=t.phy=t.binding=t.tsf=1;t.homePhy=0;t.separate=true;
 assert(n.begin(t,reinterpret_cast<uintptr_t>(&owner),1,p.registeredLocal,nowNs,nowNs+3000000000ULL));
 assert(h.awdlNativeSearch.commit(1,p.registeredLocal,nowNs,3000000000ULL)&&h.awdlNativeSearch.bindGeneration(1,5)&&h.awdlNativeSearch.configured(1,5,nowNs));
 auto &power=h.awdlListenerContextTrace.power;
 assert(power.acquire(t));power.applied(t,ItlP2p::SharedReply::Accepted);assert(power.ready(t));
 assert(h.awdlSharedNativeCurrent()&&!h.awdlSharedNativeRoleReady());
 n.retuning=true;assert(!h.awdlSharedNativeCurrent(true));n.retuning=false;
 bool *flags[]={&h.dmaDetaching,&h.awdlIbssExclusive.ownsRadio,&p.releasePending,&p.nativeSession,&p.tx.enabled,&p.hardware.pending,&h.awdlListenerContextTrace.state.admissionClosed,&n.stopping};
 for(auto f:flags){*f=true;assert(!h.awdlSharedNativeCurrent());*f=false;assert(h.awdlSharedNativeCurrent());}
 h.loop.gated=false;assert(!h.awdlSharedNativeCurrent());h.loop.gated=true;
 p.tx.clear=false;assert(!h.awdlSharedNativeCurrent());p.tx.clear=true;
 h.awdlSharedMacResources.ready=false;assert(!h.awdlSharedNativeCurrent());h.awdlSharedMacResources.ready=true;
 h.com.sc_flags=IWM_FLAG_BGSCAN;assert(h.awdlSharedNativeCurrent(true)&&!h.awdlSharedNativeCurrent());
 h.com.sc_flags|=IWM_FLAG_RFKILL;assert(!h.awdlSharedNativeCurrent(true));h.com.sc_flags=0;
 h.awdlListenerStation.queue=1;assert(!h.awdlSharedNativeCurrent());h.awdlListenerStation.queue=2;
 h.awdlListenerStation.present=false;assert(!h.awdlSharedNativeCurrent());h.awdlListenerStation.present=true;
 p.owner=&foreign;assert(!h.awdlSharedNativeCurrent());p.owner=&owner;
 p.registeredLocal[5]^=2;assert(!h.awdlSharedNativeCurrent());p.registeredLocal[5]^=2;
 for(auto f:{IWM_FLAG_HW_ERR,IWM_FLAG_RFKILL,IWM_FLAG_SHUTDOWN,IWM_FLAG_SCANNING,IWM_FLAG_BGSCAN,IWM_FLAG_TE_ACTIVE}){h.com.sc_flags=f;assert(!h.awdlSharedNativeCurrent());}h.com.sc_flags=0;
 n.roleAccepted=true;n.epochHostNs=nowNs;assert(!h.awdlSharedNativeRoleReady());roleAllowed=true;
 assert(h.awdlSharedNativeRoleReady()&&!h.awdlSharedNativeRoleReady(true));
 n.schedule.psf=n.schedule.mif=1;n.controlCompleted=2;assert(h.awdlSharedNativeRoleReady(true));
 h.com.sc_flags=IWM_FLAG_BGSCAN;assert(h.awdlSharedNativeRoleReady(true,true)&&!h.awdlSharedNativeRoleReady(true));
 h.com.sc_flags|=IWM_FLAG_TE_ACTIVE;assert(!h.awdlSharedNativeRoleReady(true,true));h.com.sc_flags=0;
 roleAllowed=false;assert(!h.awdlSharedNativeRoleReady(true));
 nowNs=n.endNs;assert(!h.awdlSharedNativeCurrent());
}
