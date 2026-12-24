#include <cassert>
#include "NativeAbi.hpp"
#include "NativeUmi.hpp"
using NativeLayout=ItlAbi::Layout24H32;
static bool enabled=true,failAllocation=false;
static bool itlNativePeerLayoutKnown(){return enabled;}
static unsigned outstanding=0;
static void *IOMalloc(size_t n){if(failAllocation)return nullptr;++outstanding;return new uint8_t[n];}
static void IOFree(void *p,size_t){assert(outstanding);--outstanding;delete[] static_cast<uint8_t*>(p);}
static void IOLockLock(bool *p){assert(!*p);*p=true;}
static void IOLockUnlock(bool *p){assert(*p);*p=false;}
#define IOLog(...) ((void)0)

#include <cstring>
#include <vector>
#include "coexistence-native-abi.hpp"
#include "SharedNativeDiscovery.hpp"
#include "NativeDiscoverySession.hpp"
#include "NativeSearchOwner.hpp"
#include "fixtures/native_mif_oob.hpp"
#define AIRPORT_WCL 1
#define OSDynamicCast(type, object) static_cast<type *>(object)
using IOReturn=int;using SInt32=int;
constexpr int kIOReturnUnsupported=-1,kIOReturnSuccess=0,kIOReturnNotReady=-2;
static volatile SInt32 gServiceMifStages[6]={};
static void OSIncrementAtomic(volatile SInt32 *p){++*p;}
static uint64_t clockNs=100;
static uint64_t mach_absolute_time(){return clockNs;}
static void absolutetime_to_nanoseconds(uint64_t t,uint64_t *out){*out=t;}
struct OSData {
 std::vector<uint8_t> bytes;
 static OSData *withBytes(const void *p,unsigned n){auto d=new OSData;auto b=static_cast<const uint8_t*>(p);d->bytes.assign(b,b+n);return d;}
 const void *getBytesNoCopy(){return bytes.data();}void release(){delete this;}
};
struct Loop {bool gated=true;bool inGate(){return gated;}};
struct Meta {const char *getClassName(){return "IO80211AWDLPeerManager";}};
struct ItlAwdlInterface;
struct Manager;using OSObject=Manager;
struct Manager {
 uint8_t prefix[0x20]={};const uint8_t *priv=nullptr;
 ItlAwdlInterface *owner=nullptr;bool configured=false,configuring=true;Meta meta;
 Meta *getMetaClass(){return &meta;}void release(){}
};
static ItlAwdlInterface *ItlNativePmVirtualInterface(Manager *p){return p->owner;}
static bool ItlNativeAwdlConfigured(Manager *p){return p->configured;}
static bool ItlNativeAwdlConfigureInProgress(Manager *p){return p->configuring;}
struct ItlIwm {
 ItlAwdl::SharedNativeDiscovery awdlSharedNative;
 ItlAwdl::NativeDiscoverySession awdlNativeDiscovery;ItlAwdl::NativeSearchOwner awdlNativeSearch;
 struct {uint32_t sc_generation=5;} com;
 unsigned sent=0;
 IOReturn awdlNativeUmiRequest(const uint8_t *mac,const uint8_t *data,size_t count,unsigned kind){
  assert(mac[0]==2 && count && data && kind==1);++sent;return 0;
 }
 bool current=true,readable=true;
 bool awdlSharedNativeCurrent(){return current;}
 bool awdlNativeControlReadable(Loop *){return readable;}
};
struct AirportItlwm {
 ItlIwm *fHalService=nullptr;bool pinned=true;
 bool awdlControlAllowsWarmParams(ItlAwdlInterface *,uint64_t){return pinned;}
};
namespace ItlAwdl {struct {ItlAwdlInterface *owner=nullptr;bool releasePending=false;}gDataPort;}
struct apple80211_awdl_oob_request {uint8_t bytes[64]={};};
struct ItlAwdlInterface {
 uint8_t prefix[0x110]={};uint8_t *expansion=nullptr;
 struct {bool closing=false;} probeControlPin;
 bool held=false;bool *probeBSDLock=&held;
 IOReturn setAWDL_OOB_REQUEST(apple80211_awdl_oob_request *);
 Loop loop;Manager manager;AirportItlwm *controller=nullptr;bool probeStopDone=false,inactive=false;uint32_t reason=0;
 Loop *getWorkLoop(){return &loop;}bool isInactive(){return inactive;}
 AirportItlwm *getProvider(){return controller;}Manager *probeCopyPeerManager(){return &manager;}
 void recordProtocol(unsigned){}
 void setProperty(const char *,const void *,unsigned){}
 void setProperty(const char *name,uint64_t v,unsigned){if(!strcmp(name,"AWDLNativeUmiLastEntryReason"))reason=uint32_t(v);}
 IOReturn setAWDL_OOB_AUTO_REQUEST(apple80211_awdl_oob_request *);
};
#include "shared-native-oob-method.inc"
int main(){
 ItlIwm hal;AirportItlwm root;root.fHalService=&hal;ItlAwdlInterface interface;interface.controller=&root;
 alignas(8) uint8_t expansion[0x88]={};interface.expansion=expansion;
 auto pm=&interface.manager;memcpy(expansion+0x28,&pm,sizeof(pm));
 interface.manager.owner=&interface;ItlAwdl::gDataPort.owner=&interface;
 std::vector<uint8_t> storage(0x2810);memcpy(storage.data()+0x2358,nativeMifFixture,sizeof(nativeMifFixture));
 uint32_t length=sizeof(nativeMifFixture);memcpy(storage.data()+0x2808,&length,4);interface.manager.priv=storage.data();
 apple80211_awdl_oob_request request;uint16_t shortLength=uint16_t(length);memcpy(request.bytes+0x28,&shortLength,2);
 const uint8_t *supplied=storage.data()+0x2358;memcpy(request.bytes+0x30,&supplied,sizeof(supplied));
 auto &n=hal.awdlSharedNative;n.active=true;n.epoch=7;n.ticket.generation=5;memcpy(n.local,nativeMifFixtureIdentity,6);hal.awdlNativeSearch.epoch=7;
 request.bytes[4]=2;
 enabled=false;
 assert(interface.setAWDL_OOB_REQUEST(&request)==-1 && interface.reason==9);
 assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==-1 && interface.reason==9);
 enabled=true;failAllocation=true;
 assert(interface.setAWDL_OOB_REQUEST(&request)==-1 && !outstanding);
 assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==-1 && !outstanding);
 failAllocation=false;interface.probeControlPin.closing=true;
 assert(interface.setAWDL_OOB_REQUEST(&request)==-1 && !interface.held);
 assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==-1 && !interface.held);
 interface.probeControlPin.closing=false;
 memset(expansion+0x28,0,sizeof(pm));
 assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==-1 && !outstanding);
 memcpy(expansion+0x28,&pm,sizeof(pm));
 assert(!hal.sent && interface.setAWDL_OOB_REQUEST(&request)==0 && hal.sent==1 && !outstanding);
 assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==0&&interface.reason==6);
 assert(n.pendingService.size&&n.pendingService.epoch==7&&n.pendingService.expires==200000100);
 assert(!hal.awdlNativeDiscovery.open&&!hal.awdlNativeDiscovery.used);
 const auto saved=n.pendingService;
 root.pinned=false;assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==-1&&interface.reason==3);root.pinned=true;
 hal.current=false;assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==-1&&interface.reason==3);hal.current=true;
 interface.loop.gated=false;assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==-1&&interface.reason==1);interface.loop.gated=true;
 // A later request invalidates the saved revision even when admission rejects it.
 assert(saved.revision!=ItlAwdl::currentOobRevision());
 storage[0x2358+3]^=2;assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==-1&&interface.reason==5);storage[0x2358+3]^=2;
 assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==0);
 auto &d=hal.awdlNativeDiscovery;assert(d.begin(reinterpret_cast<uintptr_t>(&interface),7,5,n.local,100,1000000100));
 d.open=true;d.mifService=n.pendingService;const auto expiry=d.mifService.expires;const auto accepted=d.mifService.accepted;
 interface.manager.configured=true;interface.manager.configuring=false;clockNs=200;
 assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==0&&d.mifService.accepted==accepted+1&&d.mifService.expires==200000200);
 // A local service template can arrive before the elected parent and the driver's model agree.
 n.systemManaged=true;n.owner=reinterpret_cast<uintptr_t>(&interface);
 const uint8_t peer[]={0x1a,0x44,0xe7,0x4c,0xaf,0x82};
 memcpy(storage.data()+0x2358+3,peer,6);memcpy(storage.data()+0x2358+9,peer,6);
 assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==0 && d.mifService.size==saved.size);
 assert(!memcmp(d.mifService.bytes,saved.bytes,saved.size));
 n.owner=0;assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==-1 && !d.mifService.size);
 assert(n.pendingService.expires==expiry); // No timestamp refresh during the transfer.
 assert(!outstanding && !interface.held);
 d.close();hal.current=false;assert(interface.setAWDL_OOB_AUTO_REQUEST(&request)==-1&&interface.reason==3);
}
