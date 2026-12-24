// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <cstdio>
#include "InitialImagePolicy.hpp"
#include "CoexistenceObservation.hpp"
#include "SharedMacResources.hpp"
using namespace ItlP2p;
using S=CoexistenceSnapshot;
static void apply(CoexistenceObserver &o,ResourceCommand c,Completion proof) {
    auto t=o.begin(c,7,11);assert(t.receipt.valid());assert(o.finish(t,7,11,proof));
}
int main() {
    const char version[]="46.7e3e4b69.0";
    assert(qualifiedInitialImage(0x8086,0xa370,3,version,sizeof(version)));
    assert(!qualifiedInitialImage(0x8086,0x9df0,3,version,sizeof(version)));
    assert(!qualifiedInitialImage(0x1234,0xa370,3,version,sizeof(version)));
    assert(!qualifiedInitialImage(0x8086,0xa370,4,version,sizeof(version)));
    assert(!qualifiedInitialImage(0x8086,0xa370,3,"46.other",9));
    assert(!qualifiedInitialImage(0x8086,0xa370,3,version,3));
    assert(!qualifiedInitialImage(0x8086,0xa370,3,nullptr,32));
    CoexistenceObserver o;o.invalidate(7,11);auto stamp=o.imageStopped(7,11);
    assert(!o.initializeInventory(stamp,7,11));assert(o.imageReady(stamp,7,11));
    assert(o.initializeInventory(stamp,7,11) && !o.initializeInventory(stamp,7,11));
    auto r=o.snapshot();assert(r.v[S::InitialInventoryPolicy]==1 && r.v[S::MacAbsent]==15);
    assert(r.v[S::MacInitialAbsentMask]==15 && r.v[S::BindingInitialAbsentMask]==7);
    assert(!r.v[S::MacAuthoritativeMask] && r.v[S::PhyUnknown]==7 && r.v[S::BindingKnown]==7);
    auto absent=o.binding(1);assert(absent.known && !absent.present && absent.phy==Invalid);
    assert(!planBindingEdit(absent,7,1,true).ready()); // No invented PHY/color for an absent Binding.
    ResourceCommand c;c.context=0;c.action=1;c.channel=36;apply(o,c,Completion::FirmwareAck);
    c=ResourceCommand();c.kind=ResourceKind::Mac;c.context=0;c.action=1;c.role=5;c.tsf=0;
    apply(o,c,Completion::FirmwareAck);
    c=ResourceCommand();c.kind=ResourceKind::Binding;c.context=0;c.phy=0;c.action=1;c.macs[0]=0;
    apply(o,c,Completion::StatusAccepted);
    r=o.snapshot();assert(r.v[S::MacInitialAbsentMask]==14 && r.v[S::BindingInitialAbsentMask]==6);
    assert(r.v[S::MacAuthoritativeMask]==1 && r.v[S::Submitted]==3 && r.v[S::Completed]==3);
    SharedMacResources pool;uint64_t previous=0;
    for(unsigned i=0;i<20;++i) {
        auto t=pool.reserve(o.view(),7,11,0,1,1);assert(t.valid() && t.serial>previous);previous=t.serial;
        assert(!pool.reserve(o.view(),7,11,0,1,1).valid());assert(pool.release(t,o.view(),7,11));
    }
    auto held=pool.reserve(o.view(),7,11,0,1,1);assert(held.valid());
    c.kind=ResourceKind::Mac;c.context=0x10001;c.action=1;
    assert(!o.begin(c,7,11).receipt.valid());r=o.snapshot();
    assert(!r.v[S::InitialInventoryPolicy] && r.v[S::MacUnknown]==15 && !r.v[S::MacInitialAbsentMask]);
    assert(!pool.release(held,o.view(),7,11));
    assert(pool.hardwareStopped(held,7,11,8,12,true));o.invalidate(8,12);
    stamp=o.imageStopped(8,12);assert(o.imageReady(stamp,8,12) && o.initializeInventory(stamp,8,12));
    o.invalidate(7,11);stamp=o.imageStopped(7,11);assert(o.imageReady(stamp,7,11));
    c=ResourceCommand();c.context=0;c.action=1;apply(o,c,Completion::FirmwareAck);
    assert(!o.initializeInventory(stamp,7,11)); // Never fill missing facts after runtime commands started.
    o.invalidate(7,11);c=ResourceCommand();c.kind=ResourceKind::Mac;c.context=0;c.action=1;
    auto synthetic=o.begin(c,7,11);assert(synthetic.receipt.valid());
    assert(!o.finish(synthetic,7,11,Completion::InitialImage)); // Not a command completion kind.
    puts("PASS qualified initial-image inventory: separate provenance, strict timing/epochs, no synthetic ACK/PHY, repeated reserve/release, coverage loss and fresh-image recovery");
}
