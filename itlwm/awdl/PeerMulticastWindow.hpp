// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "PeerTable.hpp"
namespace ItlAwdl {
// Current channel-six visit on a fixed radio. Use the current EAW, not
// the next one returned by the prediction API. All clock quantities are us.
struct PeerMulticastWindow {
 bool hasSchedule=false;
 uint32_t peer=0,remaining=0,slot=0;
 // Earliest later instant worth checking. This is a scheduling hint only.
 uint32_t nextCheckUs=UINT32_MAX;
 // Forbidden's idle gate applies to schedules with at most five on-channel entries.
 static constexpr unsigned IdleMaxEntries=5, IdleAwStartUs=4000;
 void consider(const Peer &p,uint32_t gp2,bool sharedUnicast=false,uint8_t channel=6,bool sharedMulticast=false,bool bulkPeer=false,bool idleAwStart=false,uint16_t allowedSlots=0xffff,bool allowStable=false){
  if(!p.timing.consistent || p.timing.streak<2){
   if(!sharedUnicast || !allowStable || !p.timing.stableSlots || p.timing.receivedGp2!=p.syncReceivedGp2)return;
   allowedSlots&=p.timing.stableSlots;
  }
  if(!p.diagnosticId || !p.hasSync || !p.hasChannels || p.sync.awPeriod!=16 || p.sync.presenceMode!=4 ||
     !scheduleConsistentWithSync(p.sync,p.channels))return;
  // A sparse peer can be off channel for longer than the multicast freshness limit.
  constexpr uint32_t period=65536;
  const uint32_t maxAge=(sharedUnicast||sharedMulticast)?kChannelSequenceSlots*period:500000;
  static_assert(kChannelSequenceSlots*period<=kPeerTimeoutUs,"peer lifetime");
  WindowPrediction w;
  if(!predictWindowWithTxDelay(p.sync,p.syncReceivedGp2,gp2,maxAge,p.timing.txDelayUs,w))return;
  const auto allowed=[&](unsigned slot){return (allowedSlots&(1u<<slot)) && p.channels.entries[slot].channel==channel;};
  unsigned visits=0;
  for(unsigned i=0;i<p.channels.count;++i)visits+=allowed(i);
  if(!visits)return;
  hasSchedule=true;
  w.nextBoundarySequence=uint16_t(w.nextBoundarySequence-p.sync.presenceMode);
  SlotView current;
  if(!predictNextSlot(p.sync,p.channels,w,current))return;
  // Keep the three-TU channel-switch margin for sparse visits and active bulk unicast.
  const uint32_t guard=sharedUnicast && (visits<=3 || bulkPeer)?3*1024:16*1024+2048;
  const auto previous=(current.slot+kChannelSequenceSlots-1)%kChannelSequenceSlots;
  const auto next=(current.slot+1)%kChannelSequenceSlots;
  const bool onChannel=allowed(current.slot);
  const bool continued=sharedUnicast && allowed(previous);
  const bool continues=sharedUnicast && allowed(next);
  const uint32_t entry=continued?0:guard;
  // Continue across a same-channel boundary, retaining the ordinary guard at a real switch.
  const uint32_t span=w.waitMicroseconds+(continues?period:0);
  if(!onChannel || span<=guard+2000 || w.waitMicroseconds>period-entry){
   const uint32_t delay=onChannel && w.waitMicroseconds>period-entry?
       w.waitMicroseconds-(period-entry):w.waitMicroseconds+guard;
   if(delay<nextCheckUs)nextCheckUs=delay;
   return;
  }
  auto left=span-guard;
  const uint32_t freshness=maxAge-uint32_t(gp2-p.syncReceivedGp2);
  if(freshness<left)left=freshness;
  if(idleAwStart){
   if(visits>IdleMaxEntries)return;
   constexpr uint32_t awUs=period/4;
   const uint32_t phase=(period-w.waitMicroseconds)%awUs;
   if(phase+2000>=IdleAwStartUs){nextCheckUs=awUs-phase;return;}
   if(left>IdleAwStartUs-phase)left=IdleAwStartUs-phase;
  }
  if(left<=2000)return;
  if(left>remaining){peer=p.diagnosticId;slot=current.slot;remaining=left;}
 }
};
}
