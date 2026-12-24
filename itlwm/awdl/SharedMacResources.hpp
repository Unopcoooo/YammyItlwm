// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "NativeChannel.hpp"
#include "ResourceLedger.hpp"
#include "IbssCommandAuthority.hpp"

namespace ItlP2p {
// One store per controller, all calls under its command gate. Context-only
// leases reserve no stations/queues and grant no permission to send frames.
class SharedMacResources {
public:
    struct Ticket {
        uint64_t serial=0, dmaEpoch=0, ledgerEpoch=0, phyRevision=0;
        uint32_t generation=0, mac=Invalid, tsf=Invalid, binding=Invalid, phy=Invalid, role=4,lmac=0;
        bool separate=false;uint32_t homePhy=Invalid;uint64_t homePhyRevision=0;
        bool valid() const { return serial!=0; }
    };
private:
    Ticket held[4];
    Ticket scoped[4];
    ItlIbss::CommandAuthority authorities[4];
    bool everScoped[4]={},phyRestored[4]={};
    uint64_t livePhyRevision[4]={};
    ResourceCommand phyOriginal[4];
    uint64_t serial=0;
    static bool settled(const ResourceFact *f) {
        return f && !f->pending && !f->quarantined && f->presence!=Presence::Unknown;
    }
    static bool absent(const ResourceFact *f) {
        return f && f->presence==Presence::Absent && knownMacFact(*f);
    }
public:
    SharedMacResources()=default;
    SharedMacResources(const SharedMacResources &)=delete;
    SharedMacResources &operator=(const SharedMacResources &)=delete;
    bool owns(const Ticket &t) const {
        if(!t.valid() || !context(t.mac,4))return false;
        const auto &h=held[t.mac&255];
        return h.serial==t.serial && h.generation==t.generation && h.dmaEpoch==t.dmaEpoch &&
            h.ledgerEpoch==t.ledgerEpoch && h.phyRevision==t.phyRevision &&
            h.separate==t.separate && h.homePhy==t.homePhy && h.homePhyRevision==t.homePhyRevision &&
            h.mac==t.mac && h.tsf==t.tsf && h.binding==t.binding && h.phy==t.phy && h.role==t.role && h.lmac==t.lmac;
    }
    bool current(const Ticket &t,const ResourceLedger &l,uint32_t g,uint64_t dma) const {
        if(!owns(t) || !g || g!=t.generation || dma!=t.dmaEpoch ||
           l.driverGeneration()!=g || l.observationEpoch()!=t.ledgerEpoch)return false;
        const auto p=l.get(ResourceKind::Phy,t.phy&255);
        if(!(settled(p) && p->presence==Presence::Present && p->command.context==t.phy &&
            p->revision==(t.separate?livePhyRevision[t.mac&255]:t.phyRevision)))return false;
        if(!t.separate || t.homePhy==Invalid)return true;
        const auto home=l.get(ResourceKind::Phy,t.homePhy&255);
        return settled(home) && home->presence==Presence::Present && home->command.context==t.homePhy &&
            home->revision==t.homePhyRevision;
    }
    // Sync input only. This does not grant off-channel TX or a residency witness.
    bool homeReceive(const Ticket &t,const ResourceLedger &l,uint32_t g,uint64_t dma,unsigned channel,unsigned index)const {
        if(!t.separate || !current(t,l,g,dma) || (index>>4)!=(t.homePhy&255))return false;
        const auto home=l.get(ResourceKind::Phy,t.homePhy&255),mac=l.get(ResourceKind::Mac,index&15);
        if(!home || !channel || channel!=home->command.channel || !mac || !knownMacFact(*mac) ||
           mac->presence!=Presence::Present || mac->command.role!=5 || (mac->command.context&255)==(t.mac&255))return false;
        for(unsigned i=0;i<3;++i){const auto b=l.binding(i);
            if(b.known && b.present && b.generation==g && b.phy==t.homePhy)
                for(auto member:b.macs)if(member==mac->command.context)return true;
        }
        return false;
    }
    Ticket reserve(const ResourceLedger &l,uint32_t g,uint64_t dma,
                   unsigned binding,uint32_t mac,unsigned tsf,uint32_t role=4) {
        Ticket t;
        if(!g || !dma || l.driverGeneration()!=g || !context(mac,4) || tsf>=4 ||
           (role!=2 && role!=4 && role!=6) || serial==UINT64_MAX || held[mac&255].valid() || !authorities[mac&255].idle())return t;
        for(const auto &h:held)if(h.valid() && (h.separate || h.tsf==tsf))return t;
        const auto b=l.binding(binding);
        if(!b.known || !b.present || b.generation!=g || !context(b.phy,3))return t;
        const auto p=l.get(ResourceKind::Phy,b.phy&255);
        if(!settled(p) || p->presence!=Presence::Present || p->command.context!=b.phy)return t;
        // Unknown MACs may already own the proposed TSF; never infer free IDs.
        for(unsigned i=0;i<4;++i) {
            const auto f=l.get(ResourceKind::Mac,i);
            if(!knownMacFact(*f))return t;
            if(f->presence==Presence::Absent) {if(!absent(f))return t;}
            else if(f->command.tsf>=4 || f->command.tsf==tsf)return t;
        }
        if(!absent(l.get(ResourceKind::Mac,mac&255)))return t;
        for(unsigned i=0;i<3;++i) {
            const auto other=l.binding(i);
            if(!other.known)return t;
            for(auto m:other.macs)if(m!=Invalid) {
                const auto member=l.get(ResourceKind::Mac,m&255);
                if((m&255)==(mac&255) || !member || member->presence!=Presence::Present ||
                   member->command.context!=m)return t;
            }
        }
        t.serial=++serial;t.generation=g;t.dmaEpoch=dma;t.ledgerEpoch=l.observationEpoch();
        t.mac=mac;t.tsf=tsf;t.role=role;t.binding=b.binding;t.phy=b.phy;t.phyRevision=p->revision;t.lmac=b.lmac;
        held[mac&255]=t;everScoped[mac&255]=false;return t;
    }
    static bool phyConfigurationEqual(const ResourceCommand &a,const ResourceCommand &b) {
        if(a.kind!=ResourceKind::Phy || b.kind!=ResourceKind::Phy || a.context!=b.context ||
           a.channel!=b.channel || (a.phyBytes!=36 && a.phyBytes!=40) || a.phyBytes!=b.phyBytes)return false;
        for(unsigned i=0;i<a.phyBytes/4;++i)if(i!=1 && a.phyWire[i]!=b.phyWire[i])return false;
        return true;
    }
    Ticket reserveSeparate(const ResourceLedger &l,uint32_t g,uint64_t dma,unsigned homeBinding,
                           uint32_t mac,unsigned tsf,unsigned binding,unsigned phy,uint32_t role=2) {
        Ticket empty;
        if(protectedResources() || binding>=3 || phy>=3)return empty;
        const auto b=l.binding(binding);const auto p=l.get(ResourceKind::Phy,phy);
        if(!b.known || b.present || !settled(p) || p->presence!=Presence::Present ||
           !authoritativeMacCompletion(p->proof) || (p->command.phyBytes!=36 && p->command.phyBytes!=40) || p->command.phyWire[2]!=0)return empty;
        for(unsigned i=0;i<3;++i){const auto other=l.binding(i);
            if(!other.known || (other.present && (other.phy&255)==phy))return empty;}
        auto t=reserve(l,g,dma,homeBinding,mac,tsf,role);if(!t.valid())return t;
        if((t.phy&255)==phy){cancelUnused(t);return empty;}
        t.separate=true;t.homePhy=t.phy;t.homePhyRevision=t.phyRevision;
        t.binding=b.binding;t.phy=p->command.context;t.phyRevision=p->revision;t.lmac=0;
        const auto i=t.mac&255;held[i]=t;livePhyRevision[i]=p->revision;
        phyOriginal[i]=p->command;phyRestored[i]=true;return t;
    }
    // With no AP there is no station binding to borrow. Reserve PHY1 only
    // against an authoritative empty MAC/binding inventory; leave PHY0 to STA.
    Ticket reserveUnassociatedListener(const ResourceLedger &l,uint32_t g,uint64_t dma,unsigned role=6) {
        Ticket t;
        if((role!=6 && role!=2) || !g || !dma || l.driverGeneration()!=g || serial==UINT64_MAX || protectedResources())return t;
        for(unsigned i=0;i<4;++i)if(!absent(l.get(ResourceKind::Mac,i)))return t;
        for(unsigned i=0;i<3;++i){
            const auto b=l.binding(i);
            if(!b.known || b.present || b.generation!=g)return t;
        }
        const auto home=l.get(ResourceKind::Phy,0),own=l.get(ResourceKind::Phy,1);
        if(!settled(home) || home->presence!=Presence::Present || !settled(own) ||
           own->presence!=Presence::Present || !authoritativeMacCompletion(own->proof) ||
           (own->command.phyBytes!=36 && own->command.phyBytes!=40) || own->command.phyWire[2]!=0)return t;
        t.serial=++serial;t.generation=g;t.dmaEpoch=dma;t.ledgerEpoch=l.observationEpoch();
        t.mac=1;t.tsf=1;t.role=role;t.binding=l.binding(1).binding;t.separate=true;
        t.phy=own->command.context;t.phyRevision=own->revision;
        held[1]=t;everScoped[1]=false;livePhyRevision[1]=own->revision;
        phyOriginal[1]=own->command;phyRestored[1]=true;return t;
    }
    const ResourceCommand *originalPhy(const Ticket &t) const {
        return owns(t)&&t.separate?&phyOriginal[t.mac&255]:nullptr;
    }
    bool originalPhyRestored(const Ticket &t)const{return owns(t)&&t.separate&&phyRestored[t.mac&255];}
    // Only the scoped owner may advance the live PHY revision after its exact ACK.
    bool acceptPhyCompletion(const Ticket &t,const ResourceLedger &l,uint32_t g,uint64_t dma,
                             const ResourceCommand &expected,uintptr_t thread) {
        if(!owns(t) || !t.separate || !authorities[t.mac&255].allows(thread) ||
           g!=t.generation || dma!=t.dmaEpoch || l.observationEpoch()!=t.ledgerEpoch ||
           l.driverGeneration()!=g || expected.kind!=ResourceKind::Phy || expected.action!=2 ||
           expected.context!=t.phy || expected.phyBytes!=phyOriginal[t.mac&255].phyBytes)return false;
        const auto f=l.get(ResourceKind::Phy,t.phy&255);const auto home=l.get(ResourceKind::Phy,t.homePhy&255);
        const auto i=t.mac&255;
        if((t.homePhy!=Invalid && (!settled(home) || home->presence!=Presence::Present || home->revision!=t.homePhyRevision ||
           home->command.context!=t.homePhy)) || !settled(f) || f->presence!=Presence::Present ||
           !authoritativeMacCompletion(f->proof) || f->command.action!=2 ||
           livePhyRevision[i]>UINT64_MAX-2 || f->revision!=livePhyRevision[i]+2 ||
           !phyConfigurationEqual(f->command,expected))return false;
        livePhyRevision[i]=f->revision;phyRestored[i]=phyConfigurationEqual(f->command,phyOriginal[i]);return true;
    }
    bool protectedResources() const {
        for(unsigned i=0;i<4;++i)if(held[i].valid() || !authorities[i].idle())return true;
        return false;
    }
    Ticket ticket(unsigned i) const {return i<4?held[i]:Ticket();}
    bool scopedThread(uintptr_t thread) const {
        for(const auto &a:authorities)if(a.allows(thread))return true;
        return false;
    }
    class CommandScope {
        SharedMacResources &r;Ticket t;uintptr_t thread;bool entered=false;
    public:
        CommandScope(SharedMacResources &pool,const Ticket &value,const ResourceLedger &l,
                     uint32_t generation,uint64_t dma,uintptr_t caller):r(pool),t(value),thread(caller) {
            if(!r.current(t,l,generation,dma))return;
            const unsigned i=t.mac&255;
            if(!r.authorities[i].idle() && r.scoped[i].serial!=t.serial)return;
            entered=r.authorities[i].enter(thread);
            if(entered){r.scoped[i]=t;r.everScoped[i]=true;}
        }
        ~CommandScope() {
            if(!entered)return;
            const unsigned i=t.mac&255;
            if(r.scoped[i].serial!=t.serial)return;
            r.authorities[i].leave(thread);
            if(r.authorities[i].idle())r.scoped[i]=Ticket();
        }
        explicit operator bool() const {return entered;}
        CommandScope(const CommandScope &)=delete;
        CommandScope &operator=(const CommandScope &)=delete;
    };
    // Evaluate again at the real publication boundary; a command wait releases the gate.
    bool permits(const ResourceCommand &c,const ResourceLedger &l,uint32_t g,uint64_t dma,uintptr_t thread) const {
        if(!protectedResources())return true;
        const bool actor=scopedThread(thread);bool matched=false,anyHeld=false;
        for(unsigned i=0;i<4;++i) {
            if(authorities[i].allows(thread) && !current(scoped[i],l,g,dma))return false;
            if(held[i].valid())anyHeld=true;
        }
        if(!anyHeld)return !actor; // A retired scope must not block ordinary reinitialization.
        if(!ResourceLedger::validCommand(c))return false;
        if(c.kind==ResourceKind::Mac) {
            const auto f=l.get(ResourceKind::Mac,c.context&255);
            if(!f || !knownMacFact(*f))return false;
            if(c.action==1) {if(f->presence!=Presence::Absent || c.tsf>=4)return false;}
            else if(f->presence!=Presence::Present || f->command.context!=c.context ||
                    (c.action!=3 && c.tsf>=4))return false;
        }
        for(unsigned i=0;i<4;++i) {
            const auto &h=held[i];if(!h.valid())continue;
            const bool owner=authorities[i].allows(thread) && scoped[i].serial==h.serial && current(h,l,g,dma);
            if(c.kind==ResourceKind::Phy) {
                if(h.separate && (c.context&255)==(h.homePhy&255))return false; // Never modify STA PHY.
                if((c.context&255)==(h.phy&255)) {
                    if(!h.separate || !owner || c.context!=h.phy || c.action!=2 || c.phyBytes!=phyOriginal[i].phyBytes)return false;
                    for(unsigned b=0;b<3;++b){const auto view=l.binding(b);
                        if(!view.known || (view.present && view.phy==h.phy))return false;}
                    const auto &original=phyOriginal[i];
                    const bool uhb=original.phyBytes==40;
                    for(unsigned w=0;w<original.phyBytes/4;++w)
                        if(w!=1 && w!=4 && !(uhb && w==5) && c.phyWire[w]!=original.phyWire[w]){
                            const auto width=uhb?(c.phyWire[5]>>8)&255:(c.phyWire[4]>>16)&255;
                            if(w!=(uhb?7u:6u) || h.role!=6 || width!=ItlAwdl::iwmWidth80 ||
                               c.phyWire[w]!=ItlAwdl::wideRxChains(original.phyWire[w]))return false;
                        }
                    if(!phyConfigurationEqual(c,original)) {
                        const auto ci=c.phyWire[4];
                        const auto channel=uhb?ci:(ci>>8)&255;
                        const auto band=uhb?c.phyWire[5]&255:ci&255;
                        if((!ItlAwdl::nativeOperatingClass(channel)) || band!=(channel<=14?1u:0u))return false;
                        const unsigned shape=uhb?(c.phyWire[5]>>8)&0xffff:ci>>16;
                        if(shape && (h.role!=6 || !ItlAwdl::wide80First(channel) ||
                           shape!=((unsigned(ItlAwdl::wide80Ctrl(channel))<<8)|ItlAwdl::iwmWidth80)))return false;
                        if(uhb && ((c.phyWire[5]^original.phyWire[5])&0xff000000u))return false;
                    }
                    matched=true;
                }
            } else if(c.kind==ResourceKind::Mac) {
                if((c.context&255)==(h.mac&255)) {
                    if(!owner || c.context!=h.mac || (c.action!=3 && (c.tsf!=h.tsf || c.role!=h.role)))return false;
                    matched=true;
                } else if(c.action!=3 && c.tsf==h.tsf)return false;
            } else {
                bool contains=false;for(auto m:c.macs)if(m!=Invalid && (m&255)==(h.mac&255))contains=true;
                if((c.context&255)!=(h.binding&255)) {if(contains || (h.separate && c.phy==h.phy))return false;continue;}
                if(c.context!=h.binding || c.phy!=h.phy || c.lmac!=h.lmac)return false;
                auto basis=l.binding(c.context&255);
                if(h.separate && !basis.present && basis.known){basis.phy=h.phy;basis.lmac=h.lmac;}
                if(!basis.known || basis.generation!=g || basis.binding!=h.binding ||
                   basis.phy!=h.phy || basis.lmac!=h.lmac)return false;
                if(owner) {
                    const auto e=planBindingEdit(basis,g,h.mac,contains);
                    if(!e.ready() || e.action!=c.action)return false;
                    for(unsigned j=0;j<3;++j)if(e.macs[j]!=c.macs[j])return false;
                    matched=true;
                } else {
                    if(h.separate)return false;
                    bool prior=false;for(auto m:basis.macs)if(m==h.mac)prior=true;
                    if(c.action!=2 || contains!=prior || !current(h,l,g,dma))return false;
                    if(contains) {
                        bool exact=false;for(auto m:c.macs)if(m==h.mac)exact=true;
                        if(!exact)return false;
                    }
                }
            }
        }
        if(actor && !matched)return false; // A lease scope cannot mutate unrelated resources.
        if(c.kind==ResourceKind::Mac && c.action==3) {
            for(unsigned i=0;i<3;++i) {
                const auto b=l.binding(i);if(!b.known)return false;
                for(auto m:b.macs)if(m!=Invalid && (m&255)==(c.context&255))return false;
            }
        }
        return true;
    }
    bool release(const Ticket &t,const ResourceLedger &l,uint32_t g,uint64_t dma) {
        if(!current(t,l,g,dma) || !absent(l.get(ResourceKind::Mac,t.mac&255)))return false;
        for(unsigned i=0;i<3;++i) {
            const auto b=l.binding(i);if(!b.known)return false;
            for(auto m:b.macs)if(m!=Invalid && (m&255)==(t.mac&255))return false;
        }
        if(t.separate) {
            const auto b=l.binding(t.binding&255);
            if(!phyRestored[t.mac&255] || !b.known || b.present)return false;
            for(unsigned i=0;i<3;++i){const auto other=l.binding(i);
                if(!other.known || (other.present && other.phy==t.phy))return false;}
        }
        held[t.mac&255]=Ticket();return true;
    }
    // The native guard prevents any protected MAC mutation without a scope.
    // An unused host claim therefore needs no reset or synthetic firmware ACK.
    bool cancelUnused(const Ticket &t) {
        if(!owns(t) || everScoped[t.mac&255] || !authorities[t.mac&255].idle())return false;
        held[t.mac&255]=Ticket();return true;
    }
    // Explicit physical-stop path only: generation/timeout alone cannot release.
    // Caller must prove firmware halt/reset AND actual DMA quiescence first.
    bool hardwareStopped(const Ticket &t,uint32_t oldGeneration,uint64_t oldDma,
                         uint32_t newGeneration,uint64_t newDma,bool firmwareStoppedAndDmaQuiesced) {
        if(!owns(t) || !firmwareStoppedAndDmaQuiesced || oldGeneration!=t.generation || oldDma!=t.dmaEpoch ||
           !newGeneration || !newDma || oldDma==UINT64_MAX || newDma<=oldDma)return false;
        held[t.mac&255]=Ticket();return true;
    }
};
}
