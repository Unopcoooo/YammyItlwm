// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "ProtocolModel.hpp"
#include "ActionBuilder.hpp"
#include "NativeSyncProfile.hpp"

namespace ItlAwdl {
// One elected parent, in the GP2 domain of this radio. The channel mask is
// the intersection with the PHY actually leased to this session.
struct SharedFollowerWindow {
    ElectionView tree = {};
    uint32_t boundary = 0;
    uint16_t aw = 0, slots = 0;
    uint8_t masterChannel = 0;

    bool common(uint16_t sequence) const {
        return slots & (1u << ((sequence / NativeSyncProfile::presence) % kChannelSequenceSlots));
    }
    // Measure both advertised schedules in GP2 time; slot numbers alone need not line up.
    uint32_t overlapUs(uint16_t localSlots,uint32_t localZero)const {
        constexpr uint32_t period=NativeSyncProfile::periodUs;
        uint32_t elapsed=boundary-localZero,total=0;
        const unsigned peerSlot=aw/NativeSyncProfile::presence;
        for(unsigned i=0;i<kChannelSequenceSlots;++i,elapsed+=period){
            if(!(slots&(1u<<((peerSlot+i)%16))))continue;
            const auto index=elapsed/period%16,phase=elapsed%period;
            if(localSlots&(1u<<index))total+=period-phase;
            if(localSlots&(1u<<((index+1)%16)))total+=phase;
        }
        return total;
    }
    static constexpr uint32_t NoScanGap=UINT32_MAX;
    uint32_t scanDelayFrom(uint32_t gp2,uint32_t awayUs,uint32_t offset) const {
        constexpr uint32_t period=NativeSyncProfile::periodUs,cycle=period*kChannelSequenceSlots;
        const uint32_t phase=gp2-boundary;
        if(!slots||slots==0xffff||phase>=period||!awayUs||awayUs>=cycle)return NoScanGap;
        const unsigned current=(aw/NativeSyncProfile::presence)%kChannelSequenceSlots;
        while(offset<cycle){
            const uint32_t elapsed=phase+offset;
            const unsigned index=(current+elapsed/period)%kChannelSequenceSlots;
            uint32_t gap=period-elapsed%period;
            if(!(slots&(1u<<index))){
                for(unsigned ahead=1;ahead<kChannelSequenceSlots &&
                    !(slots&(1u<<((index+ahead)%kChannelSequenceSlots)));++ahead)gap+=period;
                if(gap>=awayUs)return offset;
            }
            offset+=gap;
        }
        return NoScanGap;
    }
    // A dense schedule has no fitting gap; retain scan progress.
    uint32_t scanDelay(uint32_t gp2,uint32_t awayUs) const {
        const auto delay=scanDelayFrom(gp2,awayUs,0);
        return delay==NoScanGap?0:delay;
    }

    bool resolvePeer(const Peer &peer,uint32_t gp2,uint8_t channel,bool includeAway=false) {
        if(!peer.hasSync || !peer.hasChannels || !peer.timing.consistent || peer.timing.streak<2 ||
           peer.sync.awPeriod!=NativeSyncProfile::awPeriod ||
           peer.sync.presenceMode!=NativeSyncProfile::presence ||
           !scheduleConsistentWithSync(peer.sync,peer.channels))return false;
        WindowPrediction next;
        if(!predictWindowWithTxDelay(peer.sync,peer.syncReceivedGp2,gp2,
            NativeSyncProfile::periodUs*kChannelSequenceSlots,peer.timing.txDelayUs,next))return false;
        slots=0;
        for(unsigned j=0;j<peer.channels.count;++j)
            if(peer.channels.entries[j].channel==channel)slots|=1u<<j;
        aw=uint16_t(next.nextBoundarySequence-NativeSyncProfile::presence);
        boundary=next.nextBoundaryGp2-NativeSyncProfile::periodUs;
        return slots!=0 || includeAway;
    }
    bool resolve(const PeerTable &peers, const uint8_t *local, uint32_t gp2, uint8_t channel,
                 uint32_t selfMetric=kElectionMetricInit,const uint8_t *requiredParent=nullptr) {
        // Match the metric-first election already used by the qualification MIF.
        // Discard stale or incompatible candidates before comparing them.
        tree={};slots=0;
        uint32_t metric=selfMetric,counter=1,height=0;
        const uint8_t *member=local;
        for (unsigned i=0; i<peers.count; ++i) {
            const auto &peer=peers.peers[i];
            if(requiredParent && !peerSameAddress(peer.address,requiredParent))continue;
            const auto &vote=peer.election;
            if (!peer.hasElection || !peer.sawV2 ||
                !peerSameAddress(vote.masterAddress,peer.sync.masterAddress) ||
                !actionUnicastAddress(vote.masterAddress) || vote.height>=kElectionTreeMaxHeight ||
                peerSameAddress(vote.syncAddress,local) || peerSameAddress(vote.masterAddress,local)) continue;
            if(vote.masterMetric<metric || (vote.masterMetric==metric && vote.masterCounter<counter))continue;
            if(vote.masterMetric==metric && vote.masterCounter==counter &&
               (vote.height>height || (vote.height==height && memcmp(peer.address,member,6)<=0)))continue;
            SharedFollowerWindow candidate;
            if(!candidate.resolvePeer(peer,gp2,channel))continue;
            slots=candidate.slots;boundary=candidate.boundary;aw=candidate.aw;
            metric=vote.masterMetric;counter=vote.masterCounter;
            height=vote.height;member=peer.address;
            memcpy(tree.masterAddress,vote.masterAddress,6);
            memcpy(tree.syncAddress,peer.address,6);
            tree.masterMetric=metric;tree.masterCounter=counter;tree.height=height+1;
            masterChannel=peer.sync.masterChannel;
        }
        return slots!=0;
    }
};
}
