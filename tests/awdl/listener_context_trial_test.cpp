// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <cstddef>
#include <cstring>
#include <cstdio>
#include <initializer_list>
#include "coexistence-native-abi.hpp"
#include "ResourceWire.hpp"
#include "ListenerContextTrial.hpp"
#include "ListenerContextTrace.hpp"
using namespace ItlP2p;
struct Radio {
    ResourceLedger data;SharedMacResources pool;ListenerTrialState state;
    unsigned commands=0,fail=0,skip=0,refuse=0;bool ready=true,association=true,changeAssociation=false,changePhy=false,peer=false,reenter=false;
    uint32_t gen=7;uint64_t dma=11;bool invalidAddress=false,legacy=false,separate=false;uint32_t role=2;
    iwm_binding_cmd lastBinding={};
    Radio(bool uhb=false,unsigned chains=0x1234){
        data.invalidate(gen);ResourceCommand c;c.context=0;c.action=1;c.channel=36;apply(c);
        iwm_phy_context_cmd phy={};phy.id_and_color=htole32(1);phy.action=htole32(1);phy.ci.band=1;phy.ci.channel=1;
        phy.rxchain_info=htole32(chains);uint32_t detail;
        if(uhb){iwm_phy_context_cmd_uhb v={};v.id_and_color=htole32(1);v.action=htole32(1);
            v.ci.channel=htole32(1);v.ci.band=1;v.ci.reserved=0x5a;v.rxchain_info=htole32(chains);
            assert(decodeResourceWire(8,&v,sizeof(v),c,detail));}
        else assert(decodeResourceWire(8,&phy,sizeof(phy),c,detail));apply(c,Completion::FirmwareAck);
        c=ResourceCommand();c.kind=ResourceKind::Mac;c.action=3;
        for(unsigned i=0;i<4;++i){c.context=i;apply(c);}
        c.context=0;c.action=1;c.role=5;c.tsf=0;apply(c);
        c=ResourceCommand();c.kind=ResourceKind::Binding;c.action=3;c.phy=0;
        for(unsigned i=0;i<3;++i){c.context=i;apply(c);}
        c.context=0;c.action=1;c.macs[0]=0;apply(c);
    }
    void apply(ResourceCommand c,Completion proof=Completion::StatusAccepted){auto r=data.begin(c,gen);assert(r.valid());assert(data.finish(r,gen,proof));}
    bool inGate(){return true;}
    uint32_t generation(){return gen;}
    uint64_t dmaEpoch(){return dma;}
    const ResourceLedger &ledger(){return data;}
    bool reserve(SharedMacResources::Ticket &out){if(!ready)return false;out=separate?pool.reserveSeparate(data,gen,dma,0,1,1,1,1,role):pool.reserve(data,gen,dma,0,1,1,2);return out.valid();}
    bool stationCurrent(){return association;}
    bool address(uint8_t out[6]){out[0]=invalidAddress?1:2;out[5]=0x5a;return true;}
    bool twoGhz(){return false;}
    SharedReply phyCommand(bool restore){
        const auto original=pool.originalPhy(state.ticket);assert(original);
        uint8_t wire[sizeof(iwm_phy_context_cmd_uhb)]={};
        auto bytes=listenerPhyWire(wire,*original,149,restore);assert(bytes);
        return send(8,wire,bytes);
    }
    SharedReply preparePhy(){return separate?phyCommand(false):SharedReply::Accepted;}
    SharedReply retunePhy(unsigned channel,bool wide=false){
        uint8_t wire[sizeof(iwm_phy_context_cmd_uhb)]={};
        const auto bytes=listenerPhyWire(wire,*pool.originalPhy(state.ticket),channel,false,wide);
        assert(bytes);return send(IWM_PHY_CONTEXT_CMD,wire,bytes);
    }
    void configureMac(iwm_mac_ctx_cmd &){}
    bool observe(){return true;}
    bool closeAdmission(const SharedMacResources::Ticket &){state.admissionClosed=true;return true;}
    bool noDataResources(const SharedMacResources::Ticket &){return state.admissionClosed;}
    SharedReply restorePower(const SharedMacResources::Ticket &){return SharedReply::Accepted;}
    SharedReply restorePhy(const SharedMacResources::Ticket &t){
        return pool.originalPhyRestored(t)?SharedReply::Accepted:phyCommand(true);
    }
    size_t bindingBytes(){return legacy?sizeof(iwm_binding_cmd_v1):sizeof(iwm_binding_cmd);}
    SharedReply send(uint32_t id,const void *wire,size_t bytes) {
        ++commands;
        if(reenter)assert(runListenerContextTrial(*this,pool,state)==ListenerTrialResult::NotReady && state.busy);
        SharedMacResources::CommandScope scope(pool,state.ticket,data,gen,dma,1);assert(scope);
        ResourceCommand c;uint32_t detail;assert(decodeResourceWire(id,wire,bytes,c,detail));
        assert(pool.permits(c,data,gen,dma,1));
        if(c.kind==ResourceKind::Mac && c.action==1){
            const auto &m=*static_cast<const iwm_mac_ctx_cmd*>(wire);
            assert(c.role==role && c.tsf==1 && le32toh(m.filter_flags)==0 && le32toh(m.ofdm_rates)==0x15);
        }
        if(skip==commands)return SharedReply::Accepted; // A fabricated return0 cannot prove a command.
        if(refuse==commands)return SharedReply::NotSubmitted;
        apply(c,fail==commands?Completion::Ambiguous:c.kind!=ResourceKind::Binding?Completion::FirmwareAck:Completion::StatusAccepted);
        if(c.kind==ResourceKind::Phy && fail!=commands && skip!=commands)
            assert(pool.acceptPhyCompletion(state.ticket,data,gen,dma,c,1));
        if(commands==1 && changeAssociation)association=false;
        if(commands==1 && changePhy){ResourceCommand p;p.context=0;p.action=2;p.channel=44;apply(p);}
        if(commands==2 && peer){
            ResourceCommand p;p.kind=ResourceKind::Mac;p.context=2;p.action=1;p.role=4;p.tsf=2;apply(p);
            p=c;p.action=2;p.macs[2]=2;apply(p);
        }
        return fail==commands?SharedReply::Unknown:SharedReply::Accepted;
    }
    SharedReply mac(const iwm_mac_ctx_cmd &c){return send(0x28,&c,sizeof(c));}
    SharedReply binding(const iwm_binding_cmd &c,size_t n){lastBinding=c;return send(0x2b,&c,n);}
    ListenerTrialResult run(){return runListenerContextTrial(*this,pool,state);}
};
// Exercise the actual API46 command, retry and capability selection together.
struct WideRxProbe {
    enum {IEEE80211_MODE_11AC=5, IEEE80211_CHAN_VHT80=0x08000000, IEEE80211_VHTCAP_RXLDPC=0x10,
          IEEE80211_VHTCAP_SHORT_GI_80=0x20, IWM_PHY_VHT_CHANNEL_MODE80=2};
    struct {struct {SharedMacResources::Ticket ticket;} state;} awdlListenerContextTrace;
    struct {struct {
        unsigned ic_modecaps=32,ic_vhtcaps=0x03800030,ic_sup_mcs[2]={255,255},ic_ampdu_params=0x13;
        uint16_t ic_vht_rx_mcs_map=0xfffa,ic_vht_tx_mcs_map=0xfffa;
        struct {unsigned ic_flags=IEEE80211_CHAN_VHT80;}ic_channels[256];
    }sc_ic;}com;
    unsigned txMask=3;
    unsigned iwm_fw_valid_tx_ant(decltype(com)*)const{return txMask;}
    WideRxProbe *h=this;
    Radio radio{true,0x1406};
    SharedMacResources &awdlSharedMacResources=radio.pool;
    const ResourceLedger &ledger(){return radio.data;}
    unsigned generation(){return radio.gen;}
    uint64_t dmaEpoch(){return radio.dma;}
    bool listenerHt40(unsigned ch,bool wide){return ch==149 && wide;}
    SharedReply first=SharedReply::Accepted;
    unsigned commands=0;
    ResourceCommand accepted;
    SharedReply send(unsigned id,const void *bytes,size_t n){
        ResourceCommand c;uint32_t detail;
        assert(decodeResourceWire(id,bytes,n,c,detail) && c.channel==149);
        if(++commands==1 && first!=SharedReply::Accepted)return first;
        accepted=c;return SharedReply::Accepted;
    }
#include "listener-wide-rx.inc"
};
static void wideRxNegotiation(){
    for(auto reply:{SharedReply::Accepted,SharedReply::NotSubmitted,SharedReply::Unknown}){
        WideRxProbe p;p.radio.separate=true;p.radio.role=6;
        auto &t=p.awdlListenerContextTrace.state.ticket;assert(p.radio.reserve(t));
        assert(!p.listenerRxCaps(149,true).enabled());
        p.first=reply;const auto result=p.phyCommand(*p.radio.pool.originalPhy(t),false,149,true);
        if(reply==SharedReply::Unknown){assert(result==reply && p.commands==1);continue;}
        const bool dual=reply==SharedReply::Accepted;
        assert(result==SharedReply::Accepted && p.commands==(dual?1u:2u));
        p.radio.apply(p.accepted,Completion::FirmwareAck);
        const auto caps=p.listenerRxCaps(149,true);
        assert(caps.enabled() && caps.twoStreams()==dual && caps.txMap==(dual?0xfffa:0xfffe) && caps.vht==0x01800030);
        p.txMask=1;assert(p.listenerRxCaps(149,true).txMap==0xfffe);
        assert(caps.ampdu==0x13 && !p.listenerRxCaps(6,false).enabled());
        p.accepted.phyWire[7]=0x2802;p.radio.apply(p.accepted,Completion::FirmwareAck);
        assert(p.listenerRxCaps(149,true).enabled() && !p.listenerRxCaps(149,true).twoStreams());
    }
}
int main(){
    wideRxNegotiation();
    (void)&iwm_rx_packet_payload_len;
    for(bool uhb:{false,true})for(unsigned phase=0;phase<=4;++phase){
        for(unsigned failure=0;failure<3;++failure){
            Radio t(uhb);t.separate=true;t.role=6;
            assert(t.reserve(t.state.ticket));const auto &ticket=t.state.ticket;
            assert(t.retunePhy(6)==SharedReply::Accepted);
            iwm_mac_ctx_cmd before={},after={};uint8_t local[]={2,0,0,0,0,1};
            assert(listenerMac(before,ticket,local,true) && t.mac(before)==SharedReply::Accepted);
            assert(listenerMac(after,ticket,local,false));before.action=after.action=htole32(2);
            iwm_binding_cmd bind={};assert(independentListenerBinding(bind,ticket,true));
            assert(t.binding(bind,t.bindingBytes())==SharedReply::Accepted);
            t.commands=0;
            if(failure==0)t.refuse=phase;
            else if(failure==1)t.fail=phase;
            else t.skip=phase;
            const auto result=retuneListener(t,t.pool,ticket,6,149,before,after,false,true);
            const auto expected=!phase?SharedReply::Accepted:
                failure==0?SharedReply::NotSubmitted:SharedReply::Unknown;
            assert(result==expected);
            if(result==SharedReply::Unknown){assert(t.commands==phase);continue;}
            assert(t.pool.current(ticket,t.data,t.gen,t.dma));
            assert(t.data.binding(1).present && t.data.binding(1).macs[0]==ticket.mac);
            const unsigned channel=phase?6:149;
            assert(t.data.get(ResourceKind::Phy,1)->command.channel==channel);
            assert(t.data.get(ResourceKind::Phy,0)->command.channel==36);
            if(!phase)assert(retuneListener(t,t.pool,ticket,149,6,after,before,true,false)==SharedReply::Accepted);
        }
    }
    for(bool uhb:{false,true}){
        Radio t(uhb,0x1406);t.separate=true;t.role=6;assert(t.reserve(t.state.ticket));
        const auto &ticket=t.state.ticket;
        const auto &original=*t.pool.originalPhy(ticket);
        const unsigned channels[]={149,153,157,161},positions[]={1,0,4,5};
        for(unsigned i=0;i<4;++i){
            uint8_t wire[sizeof(iwm_phy_context_cmd_uhb)]={};
            const auto bytes=listenerPhyWire(wire,original,channels[i],false,true);
            assert(bytes && wire[uhb?21:18]==2 && wire[uhb?22:19]==positions[i]);
            ResourceCommand c;uint32_t detail;
            assert(decodeResourceWire(8,wire,bytes,c,detail));
            SharedMacResources::CommandScope scope(t.pool,ticket,t.data,t.gen,t.dma,1);assert(scope);
            assert(t.pool.permits(c,t.data,t.gen,t.dma,1));
            const unsigned rx=uhb?7:6;
            assert(listenerPhyWire(wire,original,channels[i],false,true,true)==bytes);
            assert(decodeResourceWire(8,wire,bytes,c,detail) && c.phyWire[rx]==0x2806);
            assert(t.pool.permits(c,t.data,t.gen,t.dma,1));
            c.phyWire[rx]^=2;assert(!t.pool.permits(c,t.data,t.gen,t.dma,1));
            assert(listenerPhyWire(wire,original,channels[i],true,true,true)==bytes);
            assert(decodeResourceWire(8,wire,bytes,c,detail) && c.phyWire[rx]==0x1406);
            assert(listenerPhyWire(wire,original,channels[i],false,true)==bytes && decodeResourceWire(8,wire,bytes,c,detail));
            c.phyWire[uhb?5:4]^=1u<<(uhb?16:24);
            assert(!t.pool.permits(c,t.data,t.gen,t.dma,1));
            assert(!listenerPhyWire(wire,original,6,false,true));
        }
    }
    {Radio t;t.separate=true;t.role=6;assert(t.run()==ListenerTrialResult::Passed);assert(!t.pool.protectedResources());}
    for(unsigned fail=1;fail<=6;++fail){Radio t;t.separate=true;t.role=6;t.fail=fail;
        assert(t.run()==ListenerTrialResult::Quarantined);assert(t.pool.protectedResources());}

    {Radio t;t.reenter=true;assert(t.run()==ListenerTrialResult::Passed && t.commands==4 && !t.pool.protectedResources());
     assert(t.data.binding(0).macs[0]==0 && t.data.binding(0).macs[1]==Invalid);
     assert(t.data.get(ResourceKind::Mac,1)->presence==Presence::Absent);
     for(unsigned i=0;i<20;++i){t.commands=0;assert(t.run()==ListenerTrialResult::Passed);}
     assert(t.state.attempt==21);}
    for(unsigned i=1;i<=4;++i){Radio t;t.fail=i;assert(t.run()==ListenerTrialResult::Quarantined);
      assert(t.commands==i && t.pool.protectedResources());auto attempt=t.state.attempt;
      assert(t.run()==ListenerTrialResult::NotReady && t.state.attempt==attempt);}
    {Radio t;t.ready=false;assert(t.run()==ListenerTrialResult::NotReady && !t.commands);}
    {Radio t;t.invalidAddress=true;assert(t.run()==ListenerTrialResult::NotReady && !t.commands && !t.pool.protectedResources());}
    {Radio t;t.changeAssociation=true;assert(t.run()==ListenerTrialResult::Withdrawn && t.commands==2 && !t.pool.protectedResources());}
    {Radio t;t.changePhy=true;assert(t.run()==ListenerTrialResult::Quarantined && t.commands==1);}
    {Radio t;t.peer=true;assert(t.run()==ListenerTrialResult::Withdrawn &&
        (t.data.binding(0).macs[1]==2 || t.data.binding(0).macs[2]==2));}
    {Radio t;t.legacy=true;assert(t.run()==ListenerTrialResult::Passed);}
    {Radio t;t.skip=1;assert(t.run()==ListenerTrialResult::Withdrawn && !t.pool.protectedResources());}
    {Radio t;t.skip=2;assert(t.run()==ListenerTrialResult::Withdrawn && !t.pool.protectedResources());}
    {Radio t;t.skip=3;assert(t.run()==ListenerTrialResult::Quarantined && t.commands==3);}
    {Radio t;t.skip=4;assert(t.run()==ListenerTrialResult::Quarantined && t.commands==4);}
    {ListenerContextTrace t;t.count=1;t.active=0;auto &r=t.commands[0];r.command=0x28;r.generationBefore=7;r.dmaBefore=11;
     t.begin(0x28,0,9);const uint8_t reply[8]={1,2,3,4,5,6,7,8};
     t.reply(0x28,0,8,7,11,reply,8);assert(!r.responseCopied);
     t.reply(0x28,0,9,8,11,reply,8);assert(!r.responseCopied);
     t.reply(0x28,0,9,7,12,reply,8);assert(!r.responseCopied);
     t.reply(0x28,0,9,7,11,reply,8);assert(r.responseCopied==8 && !memcmp(r.response,reply,8));}
    {Radio t;assert(!t.pool.reserve(t.data,t.gen,t.dma,0,1,1,5).valid());}
    for(bool uhb:{false,true}){Radio t(uhb);t.separate=true;t.legacy=true;
     const auto original=t.data.get(ResourceKind::Phy,1)->command;
     for(unsigned n=0;n<12;++n){t.commands=0;assert(t.run()==ListenerTrialResult::Passed && t.commands==6);
       assert(!t.pool.protectedResources());assert(!t.data.binding(1).present);
       assert(t.data.binding(0).present && t.data.binding(0).macs[0]==0);
       assert(SharedMacResources::phyConfigurationEqual(original,t.data.get(ResourceKind::Phy,1)->command));}}
    for(bool uhb:{false,true})for(unsigned i=1;i<=6;++i){Radio t(uhb);t.separate=true;t.legacy=true;t.fail=i;
      assert(t.run()==ListenerTrialResult::Quarantined && t.commands==i && t.pool.protectedResources());}
    {Radio t;t.separate=true;t.changeAssociation=true;
     assert(t.run()==ListenerTrialResult::Withdrawn && !t.pool.protectedResources() && t.commands==2);}
    {Radio t;auto ticket=t.pool.reserveSeparate(t.data,t.gen,t.dma,0,1,1,1,1);assert(ticket.valid());
     const auto original=*t.pool.originalPhy(ticket);ResourceCommand change=original;change.action=2;change.channel=149;change.phyWire[1]=2;change.phyWire[4]=149<<8;
     assert(!t.pool.permits(change,t.data,t.gen,t.dma,1));
     SharedMacResources::CommandScope scope(t.pool,ticket,t.data,t.gen,t.dma,1);assert(scope);
     assert(t.pool.permits(change,t.data,t.gen,t.dma,1));
     auto wrong=change;wrong.phyWire[6]^=1;assert(!t.pool.permits(wrong,t.data,t.gen,t.dma,1));
     wrong=change;wrong.phyWire[4]|=1<<16;assert(!t.pool.permits(wrong,t.data,t.gen,t.dma,1));
     wrong=change;wrong.context=0;assert(!t.pool.permits(wrong,t.data,t.gen,t.dma,1));
     assert(!t.pool.reserve(t.data,t.gen,t.dma,0,2,2).valid());
     assert(!t.pool.acceptPhyCompletion(ticket,t.data,t.gen,t.dma,change,1));
     t.apply(change,Completion::FirmwareAck);assert(t.pool.acceptPhyCompletion(ticket,t.data,t.gen,t.dma,change,1));
     assert(t.pool.current(ticket,t.data,t.gen,t.dma) && !t.pool.originalPhyRestored(ticket));
     assert(!t.pool.release(ticket,t.data,t.gen,t.dma));
     ResourceCommand bind;bind.kind=ResourceKind::Binding;bind.context=1;bind.phy=1;bind.action=1;bind.macs[0]=1;
     assert(t.pool.permits(bind,t.data,t.gen,t.dma,1));
     t.apply(bind);assert(!t.pool.permits(change,t.data,t.gen,t.dma,1));
     t.state.ticket=ticket;
     for(unsigned channel:{6u,149u,157u,11u,44u,6u}){
        auto edit=planBindingEdit(t.data.binding(1),t.gen,ticket.mac,false);
        iwm_binding_cmd wire={};
        assert(listenerBindingWire(wire,ticket,edit,sizeof(wire),false));
        assert(t.binding(wire,sizeof(wire))==SharedReply::Accepted);
        assert(!t.data.binding(1).present);
        uint8_t phyWire[sizeof(iwm_phy_context_cmd_uhb)]={};
        const auto bytes=listenerPhyWire(phyWire,original,channel,false);
        assert(bytes && t.send(IWM_PHY_CONTEXT_CMD,phyWire,bytes)==SharedReply::Accepted);
        auto basis=t.data.binding(1);
        basis.phy=ticket.phy;basis.lmac=ticket.lmac;
        edit=planBindingEdit(basis,t.gen,ticket.mac,true);
        assert(listenerBindingWire(wire,ticket,edit,sizeof(wire),true));
        assert(t.binding(wire,sizeof(wire))==SharedReply::Accepted);
        assert(t.pool.current(ticket,t.data,t.gen,t.dma));
        assert(t.data.binding(1).macs[0]==ticket.mac && t.data.binding(0).macs[0]==0);
        assert(t.data.get(ResourceKind::Phy,1)->command.channel==channel);
        assert(t.data.get(ResourceKind::Phy,0)->command.channel==36);
     }}
    {Radio t(true);auto ticket=t.pool.reserveSeparate(t.data,t.gen,t.dma,0,1,1,1,1);assert(ticket.valid());
     const auto original=*t.pool.originalPhy(ticket);uint8_t wire[40]={};
     assert(listenerPhyWire(wire,original,149,false)==40);
     ResourceCommand c;uint32_t detail;assert(decodeResourceWire(8,wire,40,c,detail));
     assert(c.channel==149 && c.phyWire[5]==0x5a000000u);
     SharedMacResources::CommandScope scope(t.pool,ticket,t.data,t.gen,t.dma,1);assert(scope);
     assert(t.pool.permits(c,t.data,t.gen,t.dma,1));
     for(unsigned w=0;w<10;++w){auto bad=c;bad.phyWire[w]^=1;
        if(w!=1 && w!=4 && w!=5)assert(!t.pool.permits(bad,t.data,t.gen,t.dma,1));}
     auto bad=c;bad.phyWire[5]^=0x01000000;assert(!t.pool.permits(bad,t.data,t.gen,t.dma,1));
     bad=c;bad.phyWire[5]|=1<<8;assert(!t.pool.permits(bad,t.data,t.gen,t.dma,1));
     bad=c;bad.phyBytes=36;assert(!t.pool.permits(bad,t.data,t.gen,t.dma,1));
     assert(!listenerPhyWire(wire,original,200,false));}
    puts("PASS listener context-only transaction: shared four / independent six commands, exact PHY restore, repeated reuse, authoritative cleanup, ambiguity, false success, reentrancy, STA/PHY changes and latest foreign membership");
}
