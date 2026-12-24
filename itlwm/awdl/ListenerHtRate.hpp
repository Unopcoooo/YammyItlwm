// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>
namespace ItlAwdl {
// API 46 rate_n_flags v1. Single stream, HT20, long GI.
constexpr uint16_t listenerHtBit=1u<<8;
// API 46 rate_n_flags v1, VHT80 NSS2, long GI.
constexpr uint32_t listenerVht80TwoBase=(1u<<26)|(2u<<11)|(1u<<4);
constexpr uint8_t listenerVhtFloor=4;
inline uint8_t listenerVhtTwoMax(uint16_t map){
 const unsigned code=(map>>2)&3;
 return code==3?0:uint8_t(7+code);
}
inline bool listenerSisoHt(uint32_t rate){
 return rate>=listenerHtBit && rate<=listenerHtBit+7;
}
inline uint32_t listenerPhyRate(uint32_t flags){
 // Format, rate index, width, GI, STBC, duplicate-channel and VHT bits.
 return flags & (0x3fffu | (1u<<17) | (7u<<24));
}
inline bool listenerVht80Two(uint32_t flags){
 // Both guard intervals are valid. API 46 encodes the MCS in bits 0..3.
 constexpr uint32_t variable=(1u<<13)|15u;
 return (listenerPhyRate(flags)&~variable)==listenerVht80TwoBase && (flags&15u)<=9;
}
}
