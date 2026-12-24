// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace ItlP2p {
inline uint32_t listenerRxFilter(unsigned role,unsigned request) {
    const uint32_t flags=IWM_MAC_FILTER_IN_CONTROL_AND_MGMT|IWM_MAC_FILTER_ACCEPT_GRP;
    return role==6 && request==14 ? flags|IWM_MAC_FILTER_IN_PROMISC : flags;
}
// Existing API46 Beta EDCA/FIFO profile; RX policy and LISTENER union stay separate.
inline void listenerTxProfile(iwm_mac_ctx_cmd &c,bool twoGhz) {
    c.cck_short_preamble=htole32(twoGhz?0x20:0);c.short_slot=htole32(0x10);c.qos_flags=htole32(3);
    const uint16_t cwMin[4]={15,15,7,3},cwMax[4]={1023,1023,15,7},txop[4]={0,0,3008,1504};
    const uint8_t aifs[4]={7,3,2,2};
    for(unsigned i=0;i<4;++i){auto &a=c.ac[i];a.cw_min=htole16(cwMin[i]);a.cw_max=htole16(cwMax[i]);
        a.aifsn=aifs[i];a.fifos_mask=uint8_t(1u<<i);a.edca_txop=htole16(txop[i]);}
}
inline bool listenerTxProfileMatches(const iwm_mac_ctx_cmd &c,bool twoGhz) {
    iwm_mac_ctx_cmd wanted={};listenerTxProfile(wanted,twoGhz);
    if(c.cck_short_preamble!=wanted.cck_short_preamble || c.short_slot!=wanted.short_slot || c.qos_flags!=wanted.qos_flags)return false;
    for(unsigned i=0;i<5;++i){const auto &a=c.ac[i],&b=wanted.ac[i];
        if(a.cw_min!=b.cw_min || a.cw_max!=b.cw_max || a.aifsn!=b.aifsn || a.fifos_mask!=b.fifos_mask || a.edca_txop!=b.edca_txop)return false;}
    return true;
}
}
