// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "ResourceLedger.hpp"
#include "ResourceAck.hpp"

namespace ItlP2p {
// Numeric diagnostics only. No allocator, command permission, or RF capability.
struct CoexistenceSnapshot {
    enum Field { Version, Generation, DmaEpochLow, DmaEpochHigh, Submitted,
        Completed, Ambiguous, Stale, Malformed,
        PhyPresent, PhyAbsent, PhyUnknown, MacPresent, MacAbsent, MacUnknown,
        BindingPresent, BindingAbsent, BindingUnknown, BindingKnown,
        Binding0, Phy0, Member00, Member01, Member02,
        Binding1, Phy1, Member10, Member11, Member12,
        Binding2, Phy2, Member20, Member21, Member22,
        PhyChannel0, PhyChannel1, PhyChannel2,
        MacRole0, MacTsf0, MacRole1, MacTsf1, MacRole2, MacTsf2, MacRole3, MacTsf3,
        FirmwareAckCount, NativeOnlyCount, LastReplyBytes, LastReplyCommand, LastReplyFlags,
        MacAuthoritativeMask, PhyAuthoritativeMask, ImageStartupWitnessed,
        InitialInventoryPolicy, MacInitialAbsentMask, BindingInitialAbsentMask,
        ResourcePreflightResult, ResourcePreflightCount, Count };
    struct Row { uint32_t v[Count]={}; };
    static const char *name(unsigned i) {
        static const char *const names[]={"Version","Generation","DmaEpochLow","DmaEpochHigh",
            "Submitted","Completed","Ambiguous","Stale","Malformed",
            "PhyPresentMask","PhyAbsentMask","PhyUnknownMask",
            "MacPresentMask","MacAbsentMask","MacUnknownMask",
            "BindingPresentMask","BindingAbsentMask","BindingUnknownMask","BindingKnownMask",
            "Binding0","Phy0","Member00","Member01","Member02",
            "Binding1","Phy1","Member10","Member11","Member12",
            "Binding2","Phy2","Member20","Member21","Member22",
            "PhyChannel0","PhyChannel1","PhyChannel2",
            "MacRole0","MacTsf0","MacRole1","MacTsf1","MacRole2","MacTsf2","MacRole3","MacTsf3",
            "FirmwareAckCount","NativeOnlyCount","LastReplyBytes","LastReplyCommand","LastReplyFlags",
            "MacAuthoritativeMask","PhyAuthoritativeMask","ImageStartupWitnessed",
            "InitialInventoryPolicy","MacInitialAbsentMask","BindingInitialAbsentMask",
            "ResourcePreflightResult","ResourcePreflightCount"};
        static_assert(sizeof(names)/sizeof(names[0])==Count,"coexistence snapshot names");
        return i<Count?names[i]:"Unknown";
    }
    uint32_t sequence=0;
    Row row;
    // Same-gate writer; concurrent property readers never block or accept tears.
    void publish(const Row &value) {
        const auto before=__atomic_load_n(&sequence,__ATOMIC_SEQ_CST);
        if(before>=UINT32_MAX-2)return; // Saturation disables future snapshots.
        __atomic_store_n(&sequence,before+1,__ATOMIC_SEQ_CST);
        for(unsigned i=0;i<Count;++i)__atomic_store_n(&row.v[i],value.v[i],__ATOMIC_SEQ_CST);
        __atomic_store_n(&sequence,before+2,__ATOMIC_SEQ_CST);
    }
    bool read(Row &out)const {
        out={};const auto before=__atomic_load_n(&sequence,__ATOMIC_SEQ_CST);
        if(!before || (before&1) || before>=UINT32_MAX-2)return false;
        Row copy;
        for(unsigned i=0;i<Count;++i)copy.v[i]=__atomic_load_n(&row.v[i],__ATOMIC_SEQ_CST);
        if(before!=__atomic_load_n(&sequence,__ATOMIC_SEQ_CST))return false;
        out=copy;return true;
    }
};

class CoexistenceObserver {
    ResourceLedger ledger;
    uint32_t generation=0,submitted=0,completed=0,ambiguous=0,stale=0,malformed=0;
    uint64_t dmaEpoch=0;
    uint32_t firmwareAcks=0,nativeOnly=0,lastReplyBytes=0,lastReplyCommand=Invalid,lastReplyFlags=Invalid;
    bool resourceActivity=false,imageWitnessed=false;
    bool initialInventory=false;
    uint32_t preflightResult=0,preflightCount=0;
    static void increment(uint32_t &n){if(n!=UINT32_MAX)++n;}
public:
    struct Token { ResourceReceipt receipt;uint64_t dmaEpoch=0;uint32_t queue=Invalid,slot=Invalid; };
    struct ImageStamp {uint32_t generation=0;uint64_t dmaEpoch=0,ledgerEpoch=0;bool valid=false;};
    BindingSnapshot binding(unsigned id)const {return ledger.binding(id);}
    const ResourceLedger &view() const {return ledger;}
    void invalidate(uint32_t g,uint64_t e) {
        generation=g;dmaEpoch=e;ledger.invalidate(g);
        lastReplyBytes=0;lastReplyCommand=lastReplyFlags=Invalid;
        resourceActivity=false;imageWitnessed=false;
        initialInventory=false;preflightResult=0;
    }
    // Diagnostic witness only; no absent/free facts are created by this marker.
    ImageStamp imageStopped(uint32_t g,uint64_t dma) const {
        ImageStamp s;
        if(!g || !dma || g!=generation || dma!=dmaEpoch || resourceActivity)return s;
        s.generation=g;s.dmaEpoch=dma;s.ledgerEpoch=ledger.observationEpoch();s.valid=true;return s;
    }
    bool imageReady(const ImageStamp &s,uint32_t g,uint64_t dma) {
        if(!s.valid || !g || !dma || g!=generation || dma!=dmaEpoch ||
           s.generation!=g || s.dmaEpoch!=dma || s.ledgerEpoch!=ledger.observationEpoch() ||
           resourceActivity || imageWitnessed)return false;
        imageWitnessed=true;return true;
    }
    bool initializeInventory(const ImageStamp &s,uint32_t g,uint64_t dma) {
        if(!imageWitnessed || initialInventory || resourceActivity || !s.valid ||
           g!=generation || dma!=dmaEpoch || s.generation!=g || s.dmaEpoch!=dma ||
           s.ledgerEpoch!=ledger.observationEpoch())return false;
        initialInventory=ledger.initializeImageInventory(g,s.ledgerEpoch);return initialInventory;
    }
    bool initialInventoryReady() const {return initialInventory;}
    bool preflightPending() const {return initialInventory && !preflightResult;}
    void preflightFinished(bool released) {increment(preflightCount);preflightResult=released?1:2;}
    void replyObserved(uint32_t command,uint32_t bytes,uint32_t flags) {
        lastReplyCommand=command;lastReplyBytes=bytes;lastReplyFlags=flags;
    }
    Token begin(const ResourceCommand &command,uint32_t g,uint64_t e) {
        if(g!=generation || e!=dmaEpoch)invalidate(g,e);
        resourceActivity=true;
        Token t;t.dmaEpoch=e;t.receipt=ledger.begin(command,g);
        if(!t.receipt.valid() && initialInventory) {
            // An untracked command breaks initial-image coverage; never reuse that baseline.
            ledger.invalidate(g);initialInventory=false;imageWitnessed=false;preflightResult=0;
        }
        increment(submitted);return t;
    }
    // An undecodable resource command revokes all observations, not the command.
    void undecodable(uint32_t g,uint64_t e) {increment(malformed);invalidate(g,e);resourceActivity=true;}
    bool finish(const Token &t,uint32_t g,uint64_t e,Completion result) {
        if(g!=generation || e!=dmaEpoch)invalidate(g,e);
        if(t.dmaEpoch!=e || !ledger.finish(t.receipt,g,result)) {increment(stale);return false;}
        if(result==Completion::Ambiguous)increment(ambiguous);else increment(completed);
        if(result==Completion::FirmwareAck)increment(firmwareAcks);
        if(result==Completion::NativeCompleted)increment(nativeOnly);
        return true;
    }
    CoexistenceSnapshot::Row snapshot()const {
        using S=CoexistenceSnapshot;S::Row r;
        r.v[S::Version]=1;r.v[S::Generation]=generation;
        r.v[S::DmaEpochLow]=uint32_t(dmaEpoch);r.v[S::DmaEpochHigh]=uint32_t(dmaEpoch>>32);
        r.v[S::Submitted]=submitted;r.v[S::Completed]=completed;r.v[S::Ambiguous]=ambiguous;
        r.v[S::Stale]=stale;r.v[S::Malformed]=malformed;
        r.v[S::FirmwareAckCount]=firmwareAcks;r.v[S::NativeOnlyCount]=nativeOnly;
        r.v[S::LastReplyBytes]=lastReplyBytes;r.v[S::LastReplyCommand]=lastReplyCommand;r.v[S::LastReplyFlags]=lastReplyFlags;
        r.v[S::ImageStartupWitnessed]=imageWitnessed;
        r.v[S::InitialInventoryPolicy]=initialInventory?1:0;
        r.v[S::ResourcePreflightResult]=preflightResult;r.v[S::ResourcePreflightCount]=preflightCount;
        const ResourceKind kinds[]={ResourceKind::Phy,ResourceKind::Mac,ResourceKind::Binding};
        const unsigned starts[]={S::PhyPresent,S::MacPresent,S::BindingPresent};
        for(unsigned k=0;k<3;++k)for(unsigned i=0;i<(k==1?4u:3u);++i) {
            auto f=ledger.get(kinds[k],i);
            const unsigned state=f->presence==Presence::Present?0:f->presence==Presence::Absent?1:2;
            r.v[starts[k]+state]|=1u<<i;
            if(k<2 && f->presence!=Presence::Unknown && authoritativeMacCompletion(f->proof))
                r.v[k==0?S::PhyAuthoritativeMask:S::MacAuthoritativeMask]|=1u<<i;
            if(f->presence==Presence::Absent && f->proof==Completion::InitialImage && k!=0)
                r.v[k==1?S::MacInitialAbsentMask:S::BindingInitialAbsentMask]|=1u<<i;
        }
        for(unsigned i=0;i<3;++i) {
            const auto b=ledger.binding(i);const unsigned at=S::Binding0+5*i;
            for(unsigned j=0;j<5;++j)r.v[at+j]=Invalid;
            if(!b.known)continue;
            r.v[S::BindingKnown]|=1u<<i;r.v[at]=b.binding;r.v[at+1]=b.phy;
            for(unsigned j=0;j<3;++j)r.v[at+2+j]=b.macs[j];
        }
        for(unsigned i=0;i<3;++i) {
            const auto f=ledger.get(ResourceKind::Phy,i);
            r.v[S::PhyChannel0+i]=f->presence==Presence::Present?f->command.channel:Invalid;
        }
        for(unsigned i=0;i<4;++i) {
            const auto f=ledger.get(ResourceKind::Mac,i);const unsigned at=S::MacRole0+2*i;
            r.v[at]=r.v[at+1]=Invalid;
            if(f->presence==Presence::Present) {r.v[at]=f->command.role;r.v[at+1]=f->command.tsf;}
        }
        return r;
    }
};
}
