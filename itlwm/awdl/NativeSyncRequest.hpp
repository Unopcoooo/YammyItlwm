// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "NativeAbi.hpp"
#include <stdint.h>
#include <stddef.h>
#include <string.h>
namespace ItlAwdl {
// Only the exact observed24H32 local-address request. This is not role/RF authority.
inline unsigned nativeLocalSyncRequest(const void *payload,size_t length,const uint8_t local[6]){
 if(!payload||length!=ItlAbi::Layout24H32::SyncBytes||!local)return 1;
 auto p=static_cast<const uint8_t*>(payload);
 const auto word=[&](unsigned n){return uint32_t(p[n])|uint32_t(p[n+1])<<8|uint32_t(p[n+2])<<16|uint32_t(p[n+3])<<24;};
 if(word(ItlAbi::Layout24H32::SyncOp)!=0||word(ItlAbi::Layout24H32::SyncEnabled)!=1||word(ItlAbi::Layout24H32::SyncMode)!=1)return 2;
 if(p[ItlAbi::Layout24H32::SyncReserved]||p[ItlAbi::Layout24H32::SyncReserved+1]||word(ItlAbi::Layout24H32::SyncTail))return 3;
 uint8_t any=0;for(unsigned n=0;n<6;++n)any|=local[n];
 if(!any||(local[0]&1)||memcmp(p+ItlAbi::Layout24H32::SyncMac,local,6))return 4;
 return 0;
}
}
