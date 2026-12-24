// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>
#include <stddef.h>
namespace ItlP2p {
// Narrow qualification for the tested hardware/image, not all Intel variants.
inline bool qualifiedInitialImage(uint16_t vendor,uint16_t device,int family,
                                  const char *version,size_t capacity) {
    const char expected[]="46.7e3e4b69.0";
    if(vendor!=0x8086 || device!=0xa370 || family!=3 || !version || capacity<sizeof(expected))return false;
    for(size_t i=0;i<sizeof(expected);++i)if(version[i]!=expected[i])return false;
    return true;
}
}
