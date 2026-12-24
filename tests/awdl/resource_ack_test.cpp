// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <cstdio>
#include "ResourceAck.hpp"
#include "ResourceLedger.hpp"
using ItlP2p::ResourceAck;
int main() {
    ResourceAck a;
    assert(!a.arm(0,7,11,0x28,0,0) && !a.arm(1,0,11,0x28,0,0));
    assert(!a.arm(1,7,11,0x28,128,0) && !a.arm(1,7,11,0x28,0,256));
    assert(a.arm(1,7,11,0x28,0,0));a.observe(7,11,0,0,0x28,true);
    assert(a.finish(1,7,11,0,0) && !a.finish(1,7,11,0,0));
    for(unsigned mode=0;mode<6;++mode) {
        assert(a.arm(2,7,11,0x28,0,0));
        if(mode==0)a.observe(7,11,0,0,0x28,false);
        if(mode==1)a.observe(7,11,0,0,0x8,true);
        if(mode==2)a.observe(8,11,0,0,0x28,true);
        if(mode==3)a.observe(7,12,0,0,0x28,true);
        if(mode==4)a.observe(7,11,128,0,0x28,true);
        if(mode==5){a.observe(7,11,0,0,0x28,true);a.observe(7,11,0,0,0x28,true);}
        assert(!a.finish(2,7,11,0,0));
    }
    assert(a.arm(3,7,11,0x28,0,0));assert(!a.arm(4,7,11,0x28,0,0));
    a.observe(7,11,0,0,0x28,true);assert(!a.finish(3,7,11,0,0));
    assert(a.arm(5,7,11,0x28,0,255));a.invalidate();
    assert(a.arm(6,8,12,0x28,0,255));
    assert(!a.finish(5,7,11,0,255));a.observe(8,12,0,255,0x28,true);
    assert(a.finish(6,8,12,0,255));
    ItlP2p::ResourceLedger ledger;ledger.invalidate(7);
    ItlP2p::ResourceCommand binding;binding.kind=ItlP2p::ResourceKind::Binding;
    binding.context=binding.phy=binding.macs[0]=0;binding.action=1;
    auto receipt=ledger.begin(binding,7);assert(receipt.valid());
    assert(!ledger.finish(receipt,7,ItlP2p::Completion::FirmwareAck) && !ledger.binding(0).known);
    puts("PASS resource ACK correlation: physical slots, exact command, epochs, notification/duplicate/conflict rejection and stale-token safety");
}
