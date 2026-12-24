// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SharedMacResources.hpp"
#include "ForbiddenListenerBinding.hpp"
#include <stddef.h>
// Include after native iwm_binding_cmd and iwm_mac_ctx_cmd declarations.
namespace ItlP2p {
enum class SharedReply { NotSubmitted, Accepted, Unknown };
enum class RetirementResult { Waiting, Done, Quarantined };
// Transport must observe real command boundaries in the SAME ResourceLedger.
// Accepted requires authoritative post-command evidence, not send()==0. This
// transport proves queue/DMA retirement first. Restore PHY and device policy
// before releasing ownership; an ambiguous power command retains the lease.
template<class Transport> class SharedMacRetirement {
    SharedMacResources &resources;
    SharedMacResources::Ticket ticket;
    bool busy=false,done=false,quarantined=false,admissionClosed=false;
    static void word(void *p,size_t at,uint32_t v) {
        auto b=static_cast<uint8_t*>(p)+at;for(unsigned i=0;i<4;++i)b[i]=uint8_t(v>>(8*i));
    }
    RetirementResult uncertain() {quarantined=true;return RetirementResult::Quarantined;}
public:
    SharedMacRetirement(SharedMacResources &r,const SharedMacResources::Ticket &t):resources(r),ticket(t){}
    SharedMacRetirement(const SharedMacRetirement &)=delete;
    SharedMacRetirement &operator=(const SharedMacRetirement &)=delete;
    RetirementResult step(Transport &t) {
        if(done)return RetirementResult::Done;
        if(quarantined)return RetirementResult::Quarantined;
        if(busy || !t.inGate())return RetirementResult::Waiting;
        struct Busy {bool &b;explicit Busy(bool &v):b(v){b=true;}~Busy(){b=false;}}guard(busy);
        auto current=[&]{return t.inGate() && resources.current(ticket,t.ledger(),t.generation(),t.dmaEpoch());};
        if(!current())return uncertain();
        if(!admissionClosed) {
            if(!t.closeAdmission(ticket))return uncertain();
            admissionClosed=true;
        }
        // Caller must prove no station/queue ownership or DMA belongs to this lease.
        if(!t.noDataResources(ticket))return RetirementResult::Waiting;
        if(!current())return uncertain();
        auto &l=t.ledger();auto owned=l.get(ResourceKind::Mac,ticket.mac&255);
        if(!owned || !knownMacFact(*owned))return uncertain();
        if(owned->presence==Presence::Present && (owned->command.context!=ticket.mac ||
           owned->command.tsf!=ticket.tsf || owned->command.role!=ticket.role))return uncertain();
        auto b=l.binding(ticket.binding&255);
        if(!b.known || b.binding!=ticket.binding ||
           (b.phy!=ticket.phy && (b.present || !ticket.separate)))return uncertain();
        bool member=false;
        for(unsigned i=0;i<3;++i) {
            const auto other=l.binding(i);if(!other.known)return uncertain();
            for(auto mac:other.macs)if(mac!=Invalid && (mac&255)==(ticket.mac&255)) {
                if(other.binding!=ticket.binding || mac!=ticket.mac)return uncertain();
                member=true;
            }
        }
        if(member) {
            // Always remove from the LATEST membership, never restore a saved roster.
            const auto edit=planBindingEdit(b,ticket.generation,ticket.mac,false);
            if(!edit.ready() || !matchesSnapshot(edit,l.binding(ticket.binding&255)))return uncertain();
            const auto bytes=t.bindingBytes();
            iwm_binding_cmd cmd={};
            if(!listenerBindingWire(cmd,ticket,edit,bytes,false))return uncertain();
            const auto reply=t.binding(cmd,bytes);
            if(!current() || !t.noDataResources(ticket) || reply==SharedReply::Unknown)return uncertain();
            if(reply==SharedReply::NotSubmitted)return RetirementResult::Waiting;
            b=l.binding(ticket.binding&255);
            if(!b.known || b.binding!=edit.binding || b.phy!=edit.phy || b.lmac!=edit.lmac ||
               b.present!=(edit.action!=3))return uncertain();
            for(unsigned i=0;i<3;++i)if(b.macs[i]!=edit.macs[i])return uncertain();
        }
        // A command wait can release the gate; recheck all bindings before deletion.
        for(unsigned i=0;i<3;++i) {
            const auto other=l.binding(i);if(!other.known)return uncertain();
            for(auto id:other.macs)if(id!=Invalid && (id&255)==(ticket.mac&255))return uncertain();
        }
        auto mac=l.get(ResourceKind::Mac,ticket.mac&255);
        if(!mac || mac->pending || mac->quarantined || mac->presence==Presence::Unknown)return uncertain();
        if(mac->presence==Presence::Present) {
            if(mac->command.context!=ticket.mac || mac->command.tsf!=ticket.tsf ||
               mac->command.role!=ticket.role || !authoritativeMacCompletion(mac->proof))return uncertain();
            iwm_mac_ctx_cmd cmd={};word(&cmd,offsetof(iwm_mac_ctx_cmd,id_and_color),ticket.mac);word(&cmd,offsetof(iwm_mac_ctx_cmd,action),3);
            const auto reply=t.mac(cmd);
            if(!current() || !t.noDataResources(ticket) || reply==SharedReply::Unknown)return uncertain();
            if(reply==SharedReply::NotSubmitted)return RetirementResult::Waiting;
        }
        if(ticket.separate) {
            const auto reply=t.restorePhy(ticket);
            if(!current() || reply==SharedReply::Unknown)return uncertain();
            if(reply==SharedReply::NotSubmitted)return RetirementResult::Waiting;
        }
        // Do not restore PS on a fabricated send success or after a gate-wait mutation.
        mac=l.get(ResourceKind::Mac,ticket.mac&255);
        if(!mac || !knownMacFact(*mac) || mac->presence!=Presence::Absent || !t.noDataResources(ticket))return uncertain();
        for(unsigned i=0;i<3;++i){const auto b=l.binding(i);if(!b.known)return uncertain();
            for(auto id:b.macs)if(id!=Invalid && (id&255)==(ticket.mac&255))return uncertain();}
        const auto power=t.restorePower(ticket);
        if(!current() || power==SharedReply::Unknown)return uncertain();
        if(power==SharedReply::NotSubmitted)return RetirementResult::Waiting;
        if(!resources.release(ticket,l,t.generation(),t.dmaEpoch()))return uncertain();
        done=true;return RetirementResult::Done;
    }
};
}
