// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <initializer_list>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include "coexistence-native-abi.hpp"
#include "ResourceWire.hpp"
#include "SharedMacRetirement.hpp"
using namespace ItlP2p;
static constexpr uint32_t Sta=0x300, Local=0x401, Peer=0x502, Phy=0x200, Binding=0x100;
struct Fixture {
    ResourceLedger data;SharedMacResources resources;
    uint32_t gen=7;uint64_t dma=11;bool gated=true;
    SharedReply bindReply=SharedReply::Accepted,macReply=SharedReply::Accepted;
    bool reenter=false,late=false,weakMac=false,foreignBind=false,movePhy=false;
    bool skipBindingObservation=false,skipMacObservation=false,verifiedMacAck=false;
    size_t wireBytes=sizeof(iwm_binding_cmd),lastBytes=0;
    bool admissionClosed=false,allowClose=true,dataResources=false;
    unsigned bindingCalls=0,macCalls=0,powerCalls=0;SharedReply powerReply=SharedReply::Accepted;
    SharedMacRetirement<Fixture> *retirement=nullptr;
    iwm_binding_cmd lastBinding={};
    Fixture() {seed();}
    void seed(Completion macProof=Completion::StatusAccepted) {
        data.invalidate(gen);
        ResourceCommand c;c.action=1;c.context=Phy;c.channel=6;apply(c);
        c=ResourceCommand();c.kind=ResourceKind::Mac;c.action=3;
        for(unsigned i=0;i<4;++i){c.context=i;apply(c,macProof);}
        c.context=Sta;c.action=1;c.tsf=0;c.role=5;apply(c,macProof);
        c=ResourceCommand();c.kind=ResourceKind::Binding;c.action=3;c.phy=Phy;
        for(unsigned i=0;i<3;++i){c.context=i;apply(c);}
        c.context=Binding;c.action=1;c.macs[0]=Sta;apply(c);
    }
    void apply(const ResourceCommand &c,Completion result=Completion::StatusAccepted) {
        auto receipt=data.begin(c,gen);assert(receipt.valid());assert(data.finish(receipt,gen,result));
    }
    SharedMacResources::Ticket reserve(uint32_t mac=Local,unsigned tsf=1) {
        return resources.reserve(data,gen,dma,0,mac,tsf);
    }
    void create(bool peer=false) {
        ResourceCommand c;c.kind=ResourceKind::Mac;c.action=1;c.context=Local;c.tsf=1;c.role=4;apply(c);
        if(peer){c.context=Peer;c.tsf=2;apply(c);}
        c=ResourceCommand();c.kind=ResourceKind::Binding;c.context=Binding;c.phy=Phy;c.action=2;
        c.macs[0]=Sta;c.macs[1]=Local;if(peer)c.macs[2]=Peer;apply(c);
    }
    bool inGate(){return gated;}
    uint32_t generation(){return gen;}
    uint64_t dmaEpoch(){return dma;}
    ResourceLedger &ledger(){return data;}
    bool closeAdmission(const SharedMacResources::Ticket &){admissionClosed=allowClose;return allowClose;}
    bool noDataResources(const SharedMacResources::Ticket &){return admissionClosed && !dataResources;}
    SharedReply restorePower(const SharedMacResources::Ticket &t){
        ++powerCalls;assert(resources.owns(t) && noDataResources(t));
        assert(data.get(ResourceKind::Mac,t.mac&255)->presence==Presence::Absent);
        for(unsigned i=0;i<3;++i)for(auto id:data.binding(i).macs)assert(id!=t.mac);
        return powerReply;
    }
    SharedReply restorePhy(const SharedMacResources::Ticket &){return SharedReply::Unknown;}
    size_t bindingBytes(){return wireBytes;}
    SharedReply binding(const iwm_binding_cmd &wire,size_t bytes) {
        ++bindingCalls;lastBinding=wire;lastBytes=bytes;
        if(reenter){assert(retirement->step(*this)==RetirementResult::Waiting);assert(!reserve().valid());}
        if(bindReply==SharedReply::NotSubmitted)return bindReply;
        if(skipBindingObservation)return SharedReply::Accepted;
        ResourceCommand c;uint32_t detail;assert(decodeResourceWire(0x2b,&wire,bytes,c,detail));
        if(late){++dma;data.invalidate(gen);return SharedReply::Accepted;}
        apply(c,bindReply==SharedReply::Unknown?Completion::Ambiguous:Completion::StatusAccepted);
        if(foreignBind){c.context=0x101;c.action=1;c.macs[0]=Local;c.macs[1]=c.macs[2]=Invalid;apply(c);}
        if(movePhy){c=ResourceCommand();c.context=Phy;c.action=2;c.channel=44;apply(c);}
        return bindReply;
    }
    SharedReply mac(const iwm_mac_ctx_cmd &wire) {
        ++macCalls;
        assert(le32toh(wire.id_and_color)==Local && le32toh(wire.action)==3);
        if(macReply==SharedReply::NotSubmitted)return macReply;
        if(skipMacObservation)return SharedReply::Accepted;
        ResourceCommand c;uint32_t detail;assert(decodeResourceWire(0x28,&wire,sizeof(wire),c,detail));
        apply(c,macReply==SharedReply::Unknown?Completion::Ambiguous:
              weakMac?Completion::NativeCompleted:verifiedMacAck?Completion::FirmwareAck:Completion::StatusAccepted);
        return macReply;
    }
};
int main() {
    for(auto reply:{SharedReply::NotSubmitted,SharedReply::Unknown}){
      Fixture f;auto t=f.reserve();f.create();f.powerReply=reply;
      SharedMacRetirement<Fixture> retire(f.resources,t);
      assert(retire.step(f)==(reply==SharedReply::Unknown?RetirementResult::Quarantined:RetirementResult::Waiting));
      assert(f.resources.owns(t) && f.powerCalls==1 && f.macCalls==1 && f.bindingCalls==1);
    }

    (void)&iwm_rx_packet_payload_len; // Shared native ABI header also supplies response helpers.
    { Fixture f;auto a=f.reserve();assert(a.valid());assert(!f.reserve().valid());
      assert(!f.reserve(0x501).valid() && !f.reserve(Peer,1).valid());
      assert(!f.reserve(Peer,0).valid());auto b=f.reserve(Peer,2);assert(b.valid());
      assert(f.resources.release(a,f.data,f.gen,f.dma));auto next=f.reserve();assert(next.valid() && next.serial!=a.serial);
      assert(!f.resources.release(a,f.data,f.gen,f.dma));
      assert(!f.resources.hardwareStopped(a,7,11,8,12,true)); }
    { Fixture f;ResourceCommand c;c.kind=ResourceKind::Mac;c.context=Sta;c.action=2;c.role=5;c.tsf=0;
      f.apply(c,Completion::NativeCompleted);assert(!f.reserve().valid()); }
    { Fixture f;f.data.invalidate(f.gen);assert(!f.reserve().valid()); }
    { Fixture f;auto a=f.reserve();f.seed();assert(!f.resources.current(a,f.data,f.gen,f.dma));
      assert(f.resources.owns(a) && !f.resources.release(a,f.data,f.gen,f.dma)); }
    { Fixture f;f.data.invalidate(f.gen); // Current C1-style inventory: other MACs unknown.
      ResourceCommand c;c.context=Phy;c.action=1;c.channel=36;f.apply(c,Completion::NativeCompleted);
      c=ResourceCommand();c.kind=ResourceKind::Mac;c.context=Sta;c.action=1;c.role=5;c.tsf=0;
      f.apply(c,Completion::NativeCompleted);
      c=ResourceCommand();c.kind=ResourceKind::Binding;c.context=Binding;c.phy=Phy;c.action=1;c.macs[0]=Sta;
      f.apply(c);assert(!f.reserve().valid()); }
    { Fixture f;auto a=f.reserve();SharedMacRetirement<Fixture> r(f.resources,a);
      assert(r.step(f)==RetirementResult::Done && !f.bindingCalls && !f.macCalls); }
    { Fixture f;auto a=f.reserve();f.create(true);SharedMacRetirement<Fixture> r(f.resources,a);f.retirement=&r;f.reenter=true;
      assert(r.step(f)==RetirementResult::Done && !f.resources.owns(a));
      assert(f.bindingCalls==1 && f.macCalls==1 && le32toh(f.lastBinding.action)==2);
      assert(le32toh(f.lastBinding.macs[0])==Sta && le32toh(f.lastBinding.macs[1])==Peer);
      assert(f.data.binding(0).macs[0]==Sta && f.data.binding(0).macs[1]==Peer);
      assert(r.step(f)==RetirementResult::Done && f.macCalls==1); }
    for(unsigned failure=0;failure<8;++failure) {
        Fixture f;auto a=f.reserve();f.create();SharedMacRetirement<Fixture> r(f.resources,a);
        if(failure==0)f.bindReply=SharedReply::Unknown;
        if(failure==1)f.late=true;
        if(failure==2)f.macReply=SharedReply::Unknown;
        if(failure==3)f.weakMac=true;
        if(failure==4)f.foreignBind=true;
        if(failure==5)f.movePhy=true;
        if(failure==6)f.skipBindingObservation=true;
        if(failure==7)f.skipMacObservation=true;
        assert(r.step(f)==RetirementResult::Quarantined && f.resources.owns(a));
        if(failure==0 || failure==1 || failure==4 || failure==5 || failure==6)assert(!f.macCalls);
        assert(r.step(f)==RetirementResult::Quarantined && f.resources.owns(a));
    }
    { Fixture f;auto a=f.reserve();f.create();SharedMacRetirement<Fixture> r(f.resources,a);
      f.bindReply=SharedReply::NotSubmitted;assert(r.step(f)==RetirementResult::Waiting && !f.macCalls);
      f.bindReply=SharedReply::Accepted;f.macReply=SharedReply::NotSubmitted;
      assert(r.step(f)==RetirementResult::Waiting && f.resources.owns(a));
      f.macReply=SharedReply::Accepted;assert(r.step(f)==RetirementResult::Done && f.bindingCalls==2); }
    { Fixture f;auto a=f.reserve();f.create();SharedMacRetirement<Fixture> r(f.resources,a);f.gated=false;
      assert(r.step(f)==RetirementResult::Waiting && !f.bindingCalls);f.gated=true;
      f.data.invalidate(f.gen);assert(r.step(f)==RetirementResult::Quarantined);
      assert(!f.resources.hardwareStopped(a,7,11,8,11,true));
      assert(!f.resources.hardwareStopped(a,7,11,8,12,false));
      assert(f.resources.hardwareStopped(a,7,11,8,12,true)); }
    { Fixture f;auto a=f.reserve();f.create();
      ResourceCommand c;c.kind=ResourceKind::Mac;c.context=Local;c.action=2;c.role=5;c.tsf=1;f.apply(c);
      SharedMacRetirement<Fixture> r(f.resources,a);
      assert(r.step(f)==RetirementResult::Quarantined && !f.bindingCalls && !f.macCalls); }
    { Fixture f;auto a=f.reserve();f.create();
      ResourceCommand c;c.kind=ResourceKind::Binding;c.context=Binding;c.phy=Phy;c.action=2;c.macs[0]=Local;f.apply(c);
      SharedMacRetirement<Fixture> r(f.resources,a);
      assert(r.step(f)==RetirementResult::Done && le32toh(f.lastBinding.action)==3);
      assert(!f.data.binding(0).present && f.data.get(ResourceKind::Mac,0)->presence==Presence::Present); }
    { Fixture f;auto a=f.reserve();f.create();f.wireBytes=sizeof(iwm_binding_cmd_v1);
      SharedMacRetirement<Fixture> r(f.resources,a);assert(r.step(f)==RetirementResult::Done);
      assert(f.lastBytes==sizeof(iwm_binding_cmd_v1)); }
    { Fixture f;auto a=f.reserve();f.create();f.wireBytes=25;
      SharedMacRetirement<Fixture> r(f.resources,a);
      assert(r.step(f)==RetirementResult::Quarantined && !f.bindingCalls && !f.macCalls); }
    { Fixture f;auto a=f.reserve();f.create();f.dataResources=true;
      SharedMacRetirement<Fixture> r(f.resources,a);
      assert(r.step(f)==RetirementResult::Waiting && f.admissionClosed && !f.bindingCalls && !f.macCalls);
      assert(f.resources.owns(a));f.dataResources=false;assert(r.step(f)==RetirementResult::Done); }
    { Fixture f;auto a=f.reserve();f.create();f.allowClose=false;
      SharedMacRetirement<Fixture> r(f.resources,a);
      assert(r.step(f)==RetirementResult::Quarantined && !f.bindingCalls && !f.macCalls); }
    { Fixture f;f.seed(Completion::FirmwareAck);auto a=f.reserve();assert(a.valid());
      f.create();f.verifiedMacAck=true;SharedMacRetirement<Fixture> r(f.resources,a);
      assert(r.step(f)==RetirementResult::Done); }
    { Fixture f;auto a=f.reserve();f.data.invalidate(f.gen);
      assert(f.resources.cancelUnused(a) && !f.resources.cancelUnused(a)); }
    { Fixture f;auto a=f.reserve();ResourceCommand mac;
      mac.kind=ResourceKind::Mac;mac.context=Local;mac.action=1;mac.role=4;mac.tsf=1;
      assert(!f.resources.permits(mac,f.data,7,11,1));
      {
        SharedMacResources::CommandScope scope(f.resources,a,f.data,7,11,1);assert(scope);
        assert(!f.resources.cancelUnused(a));
        {SharedMacResources::CommandScope nested(f.resources,a,f.data,7,11,1);assert(nested);}
        assert(f.resources.scopedThread(1));
        SharedMacResources::CommandScope wrongThread(f.resources,a,f.data,7,11,2);assert(!wrongThread);
        assert(f.resources.permits(mac,f.data,7,11,1) && !f.resources.permits(mac,f.data,7,11,2));
        auto pending=f.data.begin(mac,7);assert(pending.valid());
        assert(!f.resources.permits(mac,f.data,7,11,1));assert(f.data.finish(pending,7,Completion::FirmwareAck));
        mac.action=2;assert(f.resources.permits(mac,f.data,7,11,1));
        mac.context=0x501;assert(!f.resources.permits(mac,f.data,7,11,1));mac.context=Local;
        mac.tsf=0;assert(!f.resources.permits(mac,f.data,7,11,1));mac.tsf=1;
        ResourceCommand sta=mac;sta.context=Sta;sta.tsf=0;sta.role=5;
        assert(!f.resources.permits(sta,f.data,7,11,1) && f.resources.permits(sta,f.data,7,11,2));
        ResourceCommand b;b.kind=ResourceKind::Binding;b.context=Binding;b.phy=Phy;b.action=2;b.macs[0]=Sta;
        assert(f.resources.permits(b,f.data,7,11,2));b.macs[1]=Local;
        assert(f.resources.permits(b,f.data,7,11,1) && !f.resources.permits(b,f.data,7,11,2));
        auto wait=f.data.begin(b,7);assert(wait.valid());
        assert(!f.resources.permits(b,f.data,7,11,2));assert(f.data.finish(wait,7,Completion::StatusAccepted));
        mac.action=3;assert(!f.resources.permits(mac,f.data,7,11,1));
        b.macs[1]=Invalid;assert(f.resources.permits(b,f.data,7,11,1) && !f.resources.permits(b,f.data,7,11,2));
        f.apply(b);assert(f.resources.permits(mac,f.data,7,11,1));f.apply(mac,Completion::FirmwareAck);
        assert(f.resources.release(a,f.data,7,11));
        assert(!f.resources.permits(sta,f.data,7,11,1) && f.resources.permits(sta,f.data,7,11,2));
        assert(!f.reserve().valid()); // Old scope still unwinding; no ABA/reuse.
      }
      assert(!f.resources.protectedResources() && f.reserve().valid()); }
    { Fixture f;auto a=f.reserve();f.create();
      SharedMacResources::CommandScope scope(f.resources,a,f.data,7,11,1);assert(scope);
      ResourceCommand phy;phy.context=Phy;phy.action=2;phy.channel=44;
      assert(!f.resources.permits(phy,f.data,7,11,1) && !f.resources.permits(phy,f.data,7,11,2));
      assert(f.resources.hardwareStopped(a,7,11,8,12,true));f.gen=8;f.dma=12;f.data.invalidate(8);
      assert(!f.resources.permits(phy,f.data,8,12,1) && f.resources.permits(phy,f.data,8,12,2)); }
    puts("PASS shared MAC reservations and local retirement: preserved latest STA/peer roster, no PHY/global reset, retry, reentry, epoch/ABA, uncertainty and physical-stop proof");
}
