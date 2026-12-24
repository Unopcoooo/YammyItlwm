// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <atomic>
#include <thread>
#include <cstdio>
#include "CoexistenceObservation.hpp"
using namespace ItlP2p;
using S=CoexistenceSnapshot;
static ResourceCommand binding(unsigned action=1) {
    ResourceCommand c;c.kind=ResourceKind::Binding;c.context=0x100;c.phy=0x200;
    c.action=action;c.macs[0]=0x300;return c;
}
int main() {
    CoexistenceSnapshot published;S::Row r;
    assert(!published.read(r));CoexistenceObserver o;
    o.invalidate(7,11);r=o.snapshot();
    assert(r.v[S::PhyUnknown]==7 && r.v[S::MacUnknown]==15 && r.v[S::BindingUnknown]==7);
    assert(!r.v[S::BindingKnown]);
    const auto image=o.imageStopped(7,11);assert(image.valid);
    assert(o.imageReady(image,7,11) && !o.imageReady(image,7,11));r=o.snapshot();
    assert(r.v[S::ImageStartupWitnessed]==1 && r.v[S::MacUnknown]==15 && r.v[S::BindingUnknown]==7);
    o.invalidate(7,11);assert(!o.imageReady(image,7,11));
    const auto interrupted=o.imageStopped(7,11);auto activity=binding();o.begin(activity,7,11);
    assert(!o.imageReady(interrupted,7,11) && !o.imageStopped(7,11).valid);
    o.invalidate(7,11);const auto malformedImage=o.imageStopped(7,11);o.undecodable(7,11);
    assert(!o.imageReady(malformedImage,7,11) && !o.imageStopped(7,11).valid);
    // Existing counters below include one deliberate malformed command here.
    o=CoexistenceObserver();o.invalidate(7,11);
    auto c=binding();auto a=o.begin(c,7,11);
    assert(a.receipt.valid() && !o.binding(0).known);
    assert(o.finish(a,7,11,Completion::NativeCompleted));
    assert(!o.binding(0).known); // Host completion alone cannot grant a binding edit.
    c.action=2;auto b=o.begin(c,7,11);assert(o.finish(b,7,11,Completion::StatusAccepted));
    auto basis=o.binding(0);assert(basis.known && basis.present && basis.macs[0]==0x300);
    auto edit=planBindingEdit(basis,7,0x401,true);
    assert(edit.ready() && edit.action==2 && edit.macs[0]==0x300 && edit.macs[1]==0x401);
    c.macs[1]=0x401;b=o.begin(c,7,11);assert(!o.binding(0).known);
    assert(o.finish(b,7,11,Completion::StatusAccepted));
    assert(!matchesSnapshot(edit,o.binding(0)) && !o.finish(b,7,11,Completion::StatusAccepted));
    r=o.snapshot();assert(r.v[S::BindingKnown]==1 && r.v[S::Member00]==0x300 && r.v[S::Member01]==0x401);
    auto remove=planBindingEdit(o.binding(0),7,0x401,false);
    assert(remove.ready() && remove.action==2 && remove.macs[0]==0x300);
    // An overlapping command cannot recover ownership merely by returning last.
    a=o.begin(c,7,11);b=o.begin(c,7,11);
    assert(!b.receipt.valid() && !o.finish(a,7,11,Completion::StatusAccepted));
    assert(!o.binding(0).known);
    o.invalidate(8,12);c=binding();a=o.begin(c,8,12);
    o.invalidate(8,13);assert(!o.finish(a,8,13,Completion::StatusAccepted));
    assert(!o.binding(0).known); // Same firmware generation, new DMA epoch.
    a=o.begin(c,8,13);o.undecodable(8,13);
    assert(!o.finish(a,8,13,Completion::StatusAccepted));
    a=o.begin(c,8,13);assert(o.finish(a,8,13,Completion::Ambiguous));
    assert(!o.binding(0).known && !o.begin(c,8,13).receipt.valid());
    o.invalidate(9,14);a=o.begin(c,9,14);
    assert(!o.finish(a,10,15,Completion::StatusAccepted));r=o.snapshot();
    assert(r.v[S::Generation]==10 && r.v[S::DmaEpochLow]==15 && r.v[S::BindingUnknown]==7);
    assert(r.v[S::Malformed]==1 && r.v[S::Ambiguous]==1);
    // Roles, TSFs and channels describe observed commands, never inferred free resources.
    assert(r.v[S::PhyChannel0]==Invalid && r.v[S::MacRole1]==Invalid);
    ResourceCommand phy;phy.kind=ResourceKind::Phy;phy.context=0x100;phy.action=1;phy.channel=149;
    a=o.begin(phy,10,15);assert(o.finish(a,10,15,Completion::NativeCompleted));
    ResourceCommand mac;mac.kind=ResourceKind::Mac;mac.context=0x201;mac.action=1;mac.role=4;mac.tsf=2;
    a=o.begin(mac,10,15);assert(o.finish(a,10,15,Completion::NativeCompleted));
    r=o.snapshot();assert(r.v[S::PhyChannel0]==149 && r.v[S::MacRole1]==4 && r.v[S::MacTsf1]==2);
    a=o.begin(mac,10,15);r=o.snapshot();assert(r.v[S::MacRole1]==Invalid);
    assert(o.finish(a,10,15,Completion::Ambiguous));r=o.snapshot();assert(r.v[S::MacTsf1]==Invalid);
    // Concurrent diagnostics must return either a coherent row or no row.
    std::atomic<bool> done{false};std::atomic<unsigned> read{0};
    std::thread writer([&]{for(unsigned i=1;i<50000;++i){S::Row v;
        for(unsigned j=0;j<S::Count;++j)v.v[j]=i;published.publish(v);}done=true;});
    do {if(published.read(r)){for(unsigned j=1;j<S::Count;++j)assert(r.v[j]==r.v[0]);++read;}}while(!done);
    writer.join();assert(read>0);
    published.sequence=UINT32_MAX-3;published.publish(r);assert(!published.read(r));
    published.publish(r);assert(!published.read(r)); // No wrap/old-row resurrection.
    for(unsigned i=0;i<S::Count;++i)assert(S::name(i));
    puts("PASS coexistence observation: preserved STA binding, real-status requirement, ambiguity, interleaving, generation/DMA revocation, coherent concurrent diagnostics and saturation");
}
