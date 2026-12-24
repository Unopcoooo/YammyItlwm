// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SharedMacRetirement.hpp"
namespace ItlP2p {
// Context-only experiment: no station, TX queue, frame or AWDL activation.
// Separate mode retunes only its unbound leased PHY, then restores its exact image.
// Workflow reference: ForbiddenItlwm 3e8d16c3 awdlCoexListener/awdlCoexMacSend.
// Wire commands and ownership use the existing IWM ABI and reservation ledger.
enum class ListenerTrialResult : uint32_t { Idle, Running, Passed, NotReady, Withdrawn, Quarantined, Retired };
struct ListenerTrialState {
    uint64_t attempt=0;
    ListenerTrialResult result=ListenerTrialResult::Idle;
    bool busy=false,admissionClosed=false;
    SharedMacResources::Ticket ticket;
};
inline bool listenerMac(iwm_mac_ctx_cmd &out,const SharedMacResources::Ticket &t,const uint8_t own[6],bool twoGhz) {
    if(!t.valid() || (t.role!=2 && t.role!=6) || !own || (own[0]&1) || !(own[0]&2))return false;
    out={};out.id_and_color=htole32(t.mac);out.action=htole32(1);
    out.mac_type=htole32(t.role);out.tsf_id=htole32(t.tsf);
    for(unsigned i=0;i<6;++i){out.node_addr[i]=own[i];out.bssid_addr[i]=own[i];}
    out.cck_rates=htole32(twoGhz?15:0);out.ofdm_rates=htole32(0x15);
    // No promiscuous/CRC/group flags; this trial never handles received frames.
    return true;
}
// The real IWM selector in ctxt.cpp chooses UHB solely from capability bit48.
// UHB is a wire layout, not proof that this AC9560 can operate in 6 GHz.
inline size_t listenerPhyWire(uint8_t out[sizeof(iwm_phy_context_cmd_uhb)],
                             const ResourceCommand &original,unsigned channel,bool restore,bool wide=false,bool dualRx=false) {
    const bool uhb=original.phyBytes==sizeof(iwm_phy_context_cmd_uhb);
    if(original.kind!=ResourceKind::Phy || (!uhb && original.phyBytes!=sizeof(iwm_phy_context_cmd)) ||
       (!restore && (!ItlAwdl::nativeOperatingClass(channel) || (wide && !ItlAwdl::wide80First(channel)))))return 0;
    for(unsigned w=0;w<original.phyBytes/4;++w)for(unsigned j=0;j<4;++j)
        out[w*4+j]=uint8_t(original.phyWire[w]>>(j*8));
    out[4]=2;out[5]=out[6]=out[7]=0;
    if(!restore){
        if(wide && dualRx){
            static_assert(offsetof(iwm_phy_context_cmd,rxchain_info)==24 && offsetof(iwm_phy_context_cmd_uhb,rxchain_info)==28,"IWM RX chain offset");
            const unsigned index=uhb?7:6;
            const uint32_t chain=ItlAwdl::wideRxChains(original.phyWire[index]);
            for(unsigned i=0;i<4;++i)out[index*4+i]=uint8_t(chain>>(i*8));
        }
        const uint8_t width=wide?ItlAwdl::iwmWidth80:0;
        const uint8_t pos=wide?ItlAwdl::wide80Ctrl(channel):0;
        if(uhb){out[16]=uint8_t(channel);out[17]=out[18]=out[19]=0;
            out[20]=channel<=14?1:0;out[21]=width;out[22]=pos;}
        else {out[16]=channel<=14?1:0;out[17]=uint8_t(channel);out[18]=width;out[19]=pos;}
    }
    return original.phyBytes;
}
// The caller has stopped new radio work and retired the current time event.
template<class Transport> __attribute__((noinline)) SharedReply retuneListener(
    Transport &t,const SharedMacResources &resources,const SharedMacResources::Ticket &ticket,
    unsigned from,unsigned to,const iwm_mac_ctx_cmd &before,const iwm_mac_ctx_cmd &after,bool fromWide=false,bool toWide=false) {
    auto current=[&]{return resources.current(ticket,t.ledger(),t.generation(),t.dmaEpoch());};
    auto editBinding=[&](bool add){
        auto basis=t.ledger().binding(ticket.binding&255);
        if(basis.known && !basis.present){basis.phy=ticket.phy;basis.lmac=ticket.lmac;}
        const auto edit=planBindingEdit(basis,t.generation(),ticket.mac,add);
        iwm_binding_cmd wire={};
        const auto bytes=t.bindingBytes();
        if(!current() || !listenerBindingWire(wire,ticket,edit,bytes,add))return SharedReply::Unknown;
        const auto result=t.binding(wire,bytes);
        if(!current())return SharedReply::Unknown;
        if(result!=SharedReply::Accepted)return result;
        const auto bound=t.ledger().binding(ticket.binding&255);
        if(!bound.known || bound.present!=add || bound.binding!=edit.binding || bound.phy!=edit.phy ||
           bound.lmac!=edit.lmac || bound.revision==basis.revision)return SharedReply::Unknown;
        for(unsigned i=0;i<3;++i)if(bound.macs[i]!=edit.macs[i])return SharedReply::Unknown;
        return SharedReply::Accepted;
    };
    auto movePhy=[&](unsigned channel,bool wide){
        const auto index=ticket.phy&255;
        const auto *prior=t.ledger().get(ResourceKind::Phy,index);
        if(!current() || !prior)return SharedReply::Unknown;
        const auto revision=prior->revision;
        const auto result=t.retunePhy(channel,wide);
        if(!current())return SharedReply::Unknown;
        if(result!=SharedReply::Accepted)return result;
        const auto *fact=t.ledger().get(ResourceKind::Phy,index);
        return fact && fact->revision>revision && fact->command.channel==channel &&
            (fact->command.phyBytes==40?(fact->command.phyWire[5]>>8)&0xffff:fact->command.phyWire[4]>>16)==
                (wide?(unsigned(ItlAwdl::wide80Ctrl(channel))<<8)|ItlAwdl::iwmWidth80:0u)?
            SharedReply::Accepted:SharedReply::Unknown;
    };
    auto updateMac=[&](const iwm_mac_ctx_cmd &cmd){
        const auto index=ticket.mac&255;
        const auto *prior=t.ledger().get(ResourceKind::Mac,index);
        if(!current() || !prior || !knownMacFact(*prior) || prior->presence!=Presence::Present)return SharedReply::Unknown;
        const auto revision=prior->revision;
        const auto result=t.mac(cmd);
        if(!current())return SharedReply::Unknown;
        if(result!=SharedReply::Accepted)return result;
        const auto *fact=t.ledger().get(ResourceKind::Mac,index);
        return fact && knownMacFact(*fact) && fact->presence==Presence::Present &&
           fact->revision>revision && fact->command.action==2 && fact->command.context==ticket.mac &&
           fact->command.role==ticket.role && fact->command.tsf==ticket.tsf?
            SharedReply::Accepted:SharedReply::Unknown;
    };
    if(!ticket.separate || from==to || !current())return SharedReply::NotSubmitted;
    const auto *phy=t.ledger().get(ResourceKind::Phy,ticket.phy&255);
    if(!phy || phy->command.channel!=from)return SharedReply::Unknown;
    const auto detached=editBinding(false);
    if(detached!=SharedReply::Accepted)return detached;
    auto result=movePhy(to,toWide);
    if(result==SharedReply::Unknown)return result;
    const bool changed=result==SharedReply::Accepted;
    if(changed){
        result=updateMac(after);
        if(result==SharedReply::Unknown)return result;
        if(result==SharedReply::Accepted){
            result=editBinding(true);
            if(result!=SharedReply::NotSubmitted)return result;
        }
        if(movePhy(from,fromWide)!=SharedReply::Accepted || updateMac(before)!=SharedReply::Accepted)
            return SharedReply::Unknown;
    }
    return editBinding(true)==SharedReply::Accepted?SharedReply::NotSubmitted:SharedReply::Unknown;
}
template<class Transport> ListenerTrialResult runListenerContextTrial(Transport &t,SharedMacResources &resources,
                                                                     ListenerTrialState &s) {
    if(s.busy || !t.inGate() || resources.protectedResources() || s.attempt==UINT64_MAX)
        return ListenerTrialResult::NotReady;
    ++s.attempt;s.result=ListenerTrialResult::NotReady;s.ticket={};s.admissionClosed=false;
    if(!t.reserve(s.ticket))return s.result;
    s.busy=true;s.result=ListenerTrialResult::Running;
    struct Busy {bool &v;~Busy(){v=false;}}busy{s.busy};
    auto current=[&]{return resources.current(s.ticket,t.ledger(),t.generation(),t.dmaEpoch());};
    uint8_t own[6]={};iwm_mac_ctx_cmd cmd={};bool attached=false;
    if(!t.address(own) || !listenerMac(cmd,s.ticket,own,t.twoGhz())) {
        resources.cancelUnused(s.ticket);return s.result=ListenerTrialResult::NotReady;
    }
    const auto prepared=t.preparePhy();
    // A definitely unsubmitted wide PHY may have fallen back to 2.4 GHz.
    cmd.cck_rates=htole32(t.twoGhz()?15:0);
    t.configureMac(cmd);
    const auto create=prepared==SharedReply::Accepted && current() && t.stationCurrent()?t.mac(cmd):prepared;
    if(create==SharedReply::Accepted && current() && t.stationCurrent()) {
        const auto f=t.ledger().get(ResourceKind::Mac,s.ticket.mac&255);
        auto basis=t.ledger().binding(s.ticket.binding&255);
        if(s.ticket.separate && basis.known && !basis.present){basis.phy=s.ticket.phy;basis.lmac=s.ticket.lmac;}
        const auto edit=planBindingEdit(basis,t.generation(),s.ticket.mac,true);
        const size_t bytes=t.bindingBytes();
        if(f && knownMacFact(*f) && f->presence==Presence::Present && f->command.context==s.ticket.mac &&
           f->command.role==s.ticket.role && f->command.tsf==s.ticket.tsf && edit.ready() &&
           (bytes==sizeof(iwm_binding_cmd) || (bytes==sizeof(iwm_binding_cmd_v1) && !edit.lmac))) {
            iwm_binding_cmd bind={};
            if(!listenerBindingWire(bind,s.ticket,edit,bytes,true))
                return s.result=ListenerTrialResult::Quarantined;
            const auto reply=t.binding(bind,bytes);
            const auto after=t.ledger().binding(s.ticket.binding&255);
            attached=reply==SharedReply::Accepted && current() && after.known && after.present &&
                after.binding==edit.binding && after.phy==edit.phy && after.lmac==edit.lmac;
            for(unsigned i=0;i<3 && attached;++i)attached=after.macs[i]==edit.macs[i];
        }
    }
    if(attached && (!current() || !t.observe()))attached=false;
    // Cleanup uses latest authoritative membership, even if association changed.
    SharedMacRetirement<Transport> retirement(resources,s.ticket);
    const auto retired=retirement.step(t);
    if(retired!=RetirementResult::Done)return s.result=ListenerTrialResult::Quarantined;
    return s.result=attached && t.stationCurrent()?ListenerTrialResult::Passed:ListenerTrialResult::Withdrawn;
}
}
