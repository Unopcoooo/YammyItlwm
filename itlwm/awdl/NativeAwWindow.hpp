// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>
#include "NativeSyncProfile.hpp"

namespace ItlAwdl {
// Publishes host-scheduled AW boundaries from the same GP2 clock that gates
// real traffic. The native manager uses this sequence while deciding whether
// a peer's real-time indication can be sent.
struct NativeAwWindowTracker {
    bool initialized=false;
    uint32_t lastSlot=0;
    uint16_t number=0;
    uint8_t publishedChannel=0;
    uint64_t firstPublishedNs=0,lastPublishedNs=0,lastNativeTrafficAnchorNs=0;

    void published(uint16_t aw,uint8_t channel,uint64_t now){
        if(!firstPublishedNs)firstPublishedNs=now;
        publishedChannel=channel;lastPublishedNs=now;
        if((aw/NativeSyncProfile::presence)%8==0)lastNativeTrafficAnchorNs=now;
    }

    bool observe(uint32_t epochGp2,uint32_t nowGp2,uint32_t &startGp2,uint16_t &awNumber){
        const uint32_t elapsed=nowGp2-epochGp2;
        if(elapsed>=0x80000000u)return false;
        const uint32_t slot=elapsed/NativeSyncProfile::periodUs;
        if(initialized&&slot<=lastSlot)return false;
        uint32_t advance=initialized&&slot>lastSlot?slot-lastSlot:1;
        if(advance>65535)advance=65535;
        uint32_t next=uint32_t(number)+advance;
        while(next>65535)next-=65535;
        number=uint16_t(next?next:1);
        lastSlot=slot;
        initialized=true;
        startGp2=epochGp2+slot*NativeSyncProfile::periodUs;
        awNumber=number;
        return true;
    }

    static uint32_t nextBoundaryUs(uint64_t nowNs,uint64_t epochNs){
        constexpr uint64_t periodNs=uint64_t(NativeSyncProfile::periodUs)*1000ULL;
        if(!epochNs||nowNs<epochNs)return 0;
        const uint64_t phase=(nowNs-epochNs)%periodNs;
        const uint64_t waitNs=periodNs-phase;
        return uint32_t((waitNs+999ULL)/1000ULL);
    }
};

// 24H32 evaluates real unicast deltas every eight AW slots. A resident PHY may
// be able to serve neither of those two slots in the installed 16-slot table.
struct NativeTrafficPeriod {
    enum Action { None, CheckMode, Baseline, Evaluate };
    static constexpr uint64_t periodNs=8ULL*NativeSyncProfile::periodUs*1000;
    uint64_t lastCheckNs=0;
    uint32_t lastPackets=0;
    uint8_t trackedChannel=0;

    bool needsPoll(uint32_t packets) const { return trackedChannel || packets!=lastPackets; }
    void finishQuietPeriod(bool nativeDataMode){ if(!nativeDataMode)trackedChannel=0; }

    Action sample(const NativeAwWindowTracker &window,const uint8_t *seq,unsigned channel,
                  uint32_t packets,uint64_t now){
        const bool traffic=packets!=lastPackets;
        lastPackets=packets;
        const auto anchor=window.lastNativeTrafficAnchorNs?window.lastNativeTrafficAnchorNs:window.firstPublishedNs;
        const bool sparse=seq[5]==16 && seq[7]==NativeSyncProfile::presence-1 &&
            channel && seq[16]!=channel && seq[16+8*12]!=channel &&
            window.publishedChannel==channel && seq[16+12*((window.number/NativeSyncProfile::presence)%16)]==channel &&
            anchor && now>=anchor && now-anchor>=2*periodNs;
        if(!sparse){trackedChannel=0;return None;}
        if(!window.lastPublishedNs || now<window.lastPublishedNs || now-window.lastPublishedNs>2*periodNs){
            lastCheckNs=0;
            return trackedChannel==channel?CheckMode:None;
        }
        if(trackedChannel!=channel || !lastCheckNs || now<lastCheckNs || now-lastCheckNs>=2*periodNs){
            if(trackedChannel!=channel)trackedChannel=traffic?uint8_t(channel):0;
            lastCheckNs=now;
            return trackedChannel?Baseline:None;
        }
        if(now-lastCheckNs<periodNs)return None;
        lastCheckNs=now;
        return Evaluate;
    }
};
}
