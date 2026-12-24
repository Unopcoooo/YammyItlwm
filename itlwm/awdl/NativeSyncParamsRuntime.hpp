// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "NativeAbi.hpp"
#include "NativeSyncProfile.hpp"
// The selected period drives actual frame construction and retained worker cadence.
IOReturn ItlIwm::awdlNativeSyncParams(void *payload,unsigned length,OSObject *owner,bool set){
 if(!payload||length!=ItlAbi::Layout24H32::ParamBytes)return kIOReturnBadArgument;
 auto loop=getMainWorkLoop();auto gate=getMainCommandGate();if(!loop||!gate)return kIOReturnNotReady;
 ItlAwdlRocLifetime lifetime(this,gate,loop);
 if(!loop->inGate()){
  struct Request{ItlIwm *hal;void *payload;unsigned length;OSObject *owner;bool set;}r{this,payload,length,owner,set};
  return gate->runAction([](OSObject*,void *arg,void*,void*,void*)->IOReturn{
   auto r=static_cast<Request*>(arg);return r->hal->awdlNativeSyncParams(r->payload,r->length,r->owner,r->set);
  },&r);
 }
 if(!owner||owner!=ItlAwdl::gDataPort.owner||ItlAwdl::gDataPort.releasePending||dmaDetaching)return kIOReturnNotReady;
 using P=ItlAwdl::NativeSyncProfile;
 auto &t=awdlNativeControlTx;
 uint32_t period=t.schedule.psfPeriodTu;
#ifdef AIRPORT_VTD
 if(awdlSharedNative.active)period=awdlSharedNative.schedule.psfPeriodTu;
#endif
 const uint32_t actual[]={0,P::awLength,P::awPeriod,P::awExtension,period,0};
 auto p=static_cast<uint8_t*>(payload);
 const bool ready=awdlNativeSyncRoleReady();
 const bool warm=set && t.resumePriorMaster && t.phase==ItlAwdl::NativeSearchControlTx::Idle;
#ifdef AIRPORT_VTD
 const bool sharedParams=awdlSharedNative.active&&awdlSharedNativeCurrent(true)&&
  ItlNativeWarmParamsAllowed(getController(),owner,awdlSharedNative.epoch);
 if(!ready&&!warm&&!sharedParams)return kIOReturnNotReady;
#else
 if(!ready&&!warm)return kIOReturnNotReady;
#endif
 if(set){
  uint32_t requestedPeriod=0;
  for(unsigned n=0;n<ItlAbi::Layout24H32::ParamWords;++n){const unsigned off=n*4;
   const uint32_t v=uint32_t(p[off])|uint32_t(p[off+1])<<8|uint32_t(p[off+2])<<16|uint32_t(p[off+3])<<24;
   if(n==ItlAbi::Layout24H32::ParamPeriod){if(!P::supportsAdvertisementPeriod(v))return kIOReturnUnsupported;requestedPeriod=v;}
   else if(v!=actual[n])return kIOReturnUnsupported;
  }
#ifdef AIRPORT_VTD
  if(awdlSharedNative.active){
   auto &n=awdlSharedNative;
   if(n.roleAccepted){if(!n.schedule.setPsfPeriod(n.ticket.generation,itlAwdlRocNowNs(),requestedPeriod))return kIOReturnNotReady;}
   else {n.requestedPeriod=requestedPeriod;n.paramsPrepared=true;}
   getMainCommandGate()->commandWakeup(&awdlListenerContextTrace.control,false);return kIOReturnSuccess;
  }
#endif
  // A configured PeerManager may program SYNC_PARAMS first on link-up.
  // Rebuild the retired local Master only inside the new pinned publication.
  if(warm)return awdlNativeStartMaster(owner,requestedPeriod,true);
  // Quiet/completed roles cannot schedule new work or silently accept a change.
  if(requestedPeriod!=actual[ItlAbi::Layout24H32::ParamPeriod]){
   if(!t.active()||!t.schedule.setPsfPeriod(t.generation,itlAwdlRocNowNs(),requestedPeriod))return kIOReturnNotReady;
   getMainCommandGate()->commandWakeup(&awdlIbssWorkPending,false);
  }
  return kIOReturnSuccess;
 }
 if(!awdlNativeSyncRoleConfirmed())return kIOReturnNotReady;
 uint8_t out[ItlAbi::Layout24H32::ParamBytes]={};
 for(unsigned n=0;n<ItlAbi::Layout24H32::ParamWords;++n)for(unsigned b=0;b<4;++b)out[n*4+b]=uint8_t(actual[n]>>(8*b));
 memcpy(payload,out,sizeof(out));return kIOReturnSuccess;
}
