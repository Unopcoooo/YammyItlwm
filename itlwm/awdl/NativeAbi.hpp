// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Opaque Apple object fields are not wire formats. Use only with the
// verified kernel, the owning object's lifetime, and its serialization gate.
namespace ItlAbi {
bool available();
// Fixed driver request formats. These are copies of request buffers, not
// accessors for live IO80211 objects. The extended BSS ABI differs by target.
struct WclRequest {
 enum : size_t {
  ScanBytes=0x1550, ScanType=0x40, ScanBssid=0x14, ScanCount=0x54, ScanList=0x58,
  // IO80211ScanRequest::getScanRequestForDriver, Sequoia 24H32.
  ScanNameCount=0x1318, ScanNames=0x131c, NameStride=56, NameLimit=10,
  NameVersion=0, NameLength=4, NameBytes=8,
  ScanStride=12, Channel=4, ChannelFlags=8, SsidLength=0x1c, Ssid=0x20,
  JoinBytes=0x2cc, JoinCount=0x214, JoinList=0x218, JoinStride=18, JoinBssid=0x21c,
  LowerAuth=0x10, UpperAuth=0x14, KeyLength=0x44, KeyCipher=0x48, KeyIndex=0x4e,
  Key=0x50, RsnLength=0xd4, Rsn=0xd6, ChannelSpec=0x228,
  BeaconData=sizeof(uint32_t), LinkEnabled=6, LinkUp=7, LinkAddress=8, LinkDebounce=12,
  Mcs=0xbc, Vht=0xcc, HeVersion=0xd4, HeMap=0xd8,
  SeqBytes=0x1e0, SeqRsn=0xdd, TahoeBytes=0x214, TahoeRsn=0x113
 };
};
static_assert(WclRequest::ScanList+400*WclRequest::ScanStride==WclRequest::ScanNameCount &&
 WclRequest::ScanNameCount+4==WclRequest::ScanNames &&
 WclRequest::NameBytes+32<=WclRequest::NameStride &&
 WclRequest::ScanNames+WclRequest::NameLimit*WclRequest::NameStride<=WclRequest::ScanBytes &&
 WclRequest::JoinList+10*WclRequest::JoinStride<=WclRequest::JoinBytes &&
 WclRequest::ChannelSpec+2<=WclRequest::JoinList+WclRequest::JoinStride &&
 WclRequest::Rsn+257<=WclRequest::JoinCount,"WCL request bounds");
struct Sequence24H32 {
 enum : size_t { Bytes=400, Version=0, Count=5, Encoding=6, Steps=7, Spare=8, Fill=9,
                 First=12, Stride=12, Slots=16, Channel=4, Flags=8 };
 static uint32_t word(const uint8_t *p){uint32_t value;memcpy(&value,p,sizeof(value));return value;}
 static const uint8_t *entry(const uint8_t *p,unsigned index){return p+First+Stride*index;}
 static_assert(First+Slots*Stride<=Bytes,"native channel sequence");
};
struct Layout24H32 {
 enum : size_t {
  PrefixWords=2, CreatePeer=352, SkyExpansion=0x110, VirtualExpansion=0x118,
  Peer=0x28, LogStream=0x78, LogPipe=0x80, ControllerExpansion=0x120, ControllerAwdl=0x188,
  RegistrationBytes=0x130, Media=0x24, ActiveMedia=0x28, Prefix=0x30, Unit=0x38, Address=0x108,
  StatsBytes=0x108, OutputPackets=8, InputPackets=24,
  Private=0x20, Payload=0x2358, LiveLength=0x2808, RequestPeer=4,
  RequestLength=0x28, RequestPointer=0x30, RequestBytes=RequestPointer+sizeof(void*),
  MaxPayload=1200, CacheBytes=0x1d0, CacheOpcode=4, CacheAddress=8,
  ElectionBytes=56, MetricBytes=12, Metric=4, Override=8, Master=0x16, MasterMetric=0x1c, SelfMetric=0x20,
  SyncBytes=24, SyncOp=0, SyncEnabled=4, SyncMac=8, SyncReserved=14, SyncMode=16, SyncTail=20,
  Capability=32, CapabilityData=4, ParamWords=6, ParamPeriod=4, ParamBytes=24
 };
 static const char *buildName(){return "24H32";}
 static const char *kernelName(){return "Darwin Kernel Version 24.6.0: Sun Aug 23 20:30:56 PDT 2026; root:xnu-11417.140.69.712.69~1/RELEASE_X86_64";}
 enum class Check { KernelMismatch, BuildPending, BuildMismatch, TableMismatch, Verified };
 static Check check(bool kernelOK,bool present,bool exact,unsigned mismatch){
  if(!kernelOK)return Check::KernelMismatch;
  if(present && !exact)return Check::BuildMismatch;
  if(mismatch)return Check::TableMismatch;
  return present?Check::Verified:Check::BuildPending;
 }
 // Advertising a creation request must never authorize private object access.
 static bool canAdvertise(Check c){return c==Check::Verified || c==Check::BuildPending;}
 static bool matches(const char *build,const uintptr_t *native,const uintptr_t *child){
  return build && !strcmp(build,buildName()) && !anchorMismatch(native,child);
 }
 static unsigned anchorMismatch(const uintptr_t *native,const uintptr_t *child){
  if(!native || !child || sizeof(void*)!=8)return 0x3f;
  // Address points, excluding the two Itanium prefix words. Compare only
  // inherited functions, never overridden or adjacent out-of-table slots.
  const unsigned anchors[]={299,CreatePeer,380,420,460,499};
  unsigned mask=0,bit=1;
  for(unsigned slot:anchors){
   if(!native[slot] || native[slot]!=child[slot])mask|=bit;
   bit<<=1;
  }
  return mask;
 }
 static bool aligned(const void *p){
  const uintptr_t a=reinterpret_cast<uintptr_t>(p);
  if(!a || (a&(sizeof(void*)-1)) || a>UINTPTR_MAX-LiveLength-4)return false;
#if defined(KERNEL) && defined(__x86_64__)
  if((a>>47)!=0x1ffff)return false;
#endif
  return true;
 }
 // Alignment and overflow checks are supplementary. The lifetime must
 // already be protected by the caller; this does not validate arbitrary memory.
 template<class T> static T *field(const void *object,size_t off){
  if(!aligned(object))return nullptr;
  T *p=nullptr;
  memcpy(&p,static_cast<const uint8_t*>(object)+off,sizeof(p));
  return aligned(p)?p:nullptr;
 }
 static uint8_t *expansion(const void *p){return field<uint8_t>(p,SkyExpansion);}
 template<class T> static T *peer(const void *p){return field<T>(expansion(p),Peer);}
 static bool controllerCleared(const void *controller){
  auto e=field<uint8_t>(controller,ControllerExpansion);
  if(!e)return false;
  uintptr_t value;memcpy(&value,e+ControllerAwdl,sizeof(value));return !value;
 }
 template<class T> static T *takeLog(uint8_t *e,size_t offset){
  T *value=field<T>(e,offset);
  if(value)memset(e+offset,0,sizeof(value));
  return value;
 }
 template<class T> static void registration(uint8_t (&bytes)[RegistrationBytes],uint32_t media,
                                          const char *prefix,uint32_t unit,const T &mac){
  static_assert(sizeof(T)==6 && Address+sizeof(T)<=RegistrationBytes,"AWDL registration MAC");
  memcpy(bytes+Media,&media,4);memcpy(bytes+ActiveMedia,&media,4);
  memcpy(bytes+Prefix,&prefix,sizeof(prefix));memcpy(bytes+Unit,&unit,4);
  memcpy(bytes+Address,&mac,sizeof(mac));
 }
 struct Snapshot {uint8_t peer[6];uint16_t length;uint8_t bytes[MaxPayload];};
 static bool capture(const void *manager,const void *request,size_t extent,Snapshot &out){
  out.length=0;
  if(!request || extent<RequestBytes || !aligned(manager))return false;
  const auto h=static_cast<const uint8_t*>(request);
  uint16_t n;memcpy(&n,h+RequestLength,sizeof(n));
  if(!n || n>MaxPayload)return false;
  const uint8_t *source;memcpy(&source,h+RequestPointer,sizeof(source));
  const auto priv=field<uint8_t>(manager,Private);
  if(!priv || reinterpret_cast<uintptr_t>(source)!=reinterpret_cast<uintptr_t>(priv)+Payload)return false;
  const auto length=reinterpret_cast<const uint32_t*>(priv+LiveLength);
  if(__atomic_load_n(length,__ATOMIC_ACQUIRE)!=n)return false;
  memcpy(out.peer,h+RequestPeer,6);memcpy(out.bytes,source,n);
  // No callback, allocation, wait or gate release between the two observations.
  __atomic_signal_fence(__ATOMIC_SEQ_CST);
  if(field<uint8_t>(manager,Private)!=priv || memcmp(h+RequestPointer,&source,sizeof(source)) ||
     memcmp(h+RequestLength,&n,sizeof(n)) || memcmp(h+RequestPeer,out.peer,6) ||
     __atomic_load_n(length,__ATOMIC_ACQUIRE)!=n || memcmp(out.bytes,source,n))return false;
  out.length=n;return true;
 }
};
static_assert(Layout24H32::Payload+Layout24H32::MaxPayload==Layout24H32::LiveLength,"PM payload span");
struct StopFlag {
 bool value=false;
 operator bool()const{return __atomic_load_n(&value,__ATOMIC_ACQUIRE);}
 StopFlag &operator=(bool next){__atomic_store_n(&value,next,__ATOMIC_RELEASE);return *this;}
};
static_assert(sizeof(StopFlag)==sizeof(bool),"keep native interface size");
}
