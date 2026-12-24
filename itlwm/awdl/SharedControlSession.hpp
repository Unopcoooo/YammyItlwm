// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "BoundedControlSchedule.hpp"
#include "NativeLinkAdvertisement.hpp"
#include "SharedMacResources.hpp"
namespace ItlP2p {
// Manual fixed-channel follower experiment. Resource lifetime is not a claim
// of exclusive RF residency; physical cadence/peer acceptance need OTA evidence.
struct SharedControlSession {
    static constexpr unsigned Capacity=8;
    struct ReceiveWitness {
        uint8_t wire[2304]={};uint32_t bytes=0,gp2=0,uid=0,fragment=0;uint64_t atNs=0;
    } witness,submittedWitness;
    struct Frame {
        ReceiveWitness witness;

        uint8_t wire[ItlAwdl::kLinkIdentityLength]={},response[64]={};
        uint32_t bytes=0,kind=0,status=0,error=0,slot=Invalid,responseBytes=0;
        uint32_t deferredUid=0,deferredFragment=0,receiveRequired=1,submissionFragment=0,eventScope=0;
        uint64_t preparedNs=0,submittedNs=0,completedNs=0;
        uint8_t syncSource[6]={};uint32_t sourceAgeUs=0;
    } frames[Capacity],warmup;
    enum class Qualification { Failed, Deferred, Passed };
    uint32_t qualificationStage=0,qualificationDeferrals=0,qualificationRefusals=0;
    bool qualificationDue()const{return nativeIdentity && schedule.psf && schedule.mif && count>=2;}
    enum StopReason:uint32_t { NoStop, SessionLimit, ReceiveLimit, FrameLimit, TransmitLimit, DataQualification };
    StopReason stopReason=NoStop;uint32_t warmupUid=0,warmupEventScope=0;bool warmupDone=false;
    struct MifReceipt {
        uint8_t wire[512]={};uint32_t bytes=0,copied=0,lane=0,reason=0,channel=0,index=0,gp2=0;
        uint64_t atNs=0;
    } mifReceipts[3]; // Last accepted home, accepted ROC, rejected MIF; bounded raw evidence.
    uint32_t homeMifAccepted=0,rocMifAccepted=0,mifRejected=0,lastBuildFailure=0;
    uint8_t radioChannel=6;bool wide80=false,ht40=false;ItlAwdl::ListenerRxCaps rxCaps;
    ItlAwdl::FixedChannelControl model;
    ItlAwdl::PeerTable peerModel={};
    uint32_t peerNextId=0;
    uint64_t peerLastNs=0,resourceSerial=0;
    uint8_t peerLocal[6]={};
    ItlAwdl::BoundedControlSchedule schedule;
    uint32_t generation=0,observed=0,count=0,reason=0;
    uint32_t deferredUid=0,deferredFragment=0,deferredFrame=Invalid,phaseDeferrals=0;
    uint64_t dma=0,endNs=0;
    bool active=false,nativeIdentity=false;
    bool open(const SharedMacResources::Ticket &t,const uint8_t source[6],uint64_t now) {
        if(active || !t.valid() || !t.separate || (t.role!=2 && t.role!=6) || !now || now>UINT64_MAX-4000000000ULL)return false;
        if(!model.reset(source,t.generation))return false;
        wide80=ht40=false;rxCaps={};
        for(auto &f:frames){memset(&f,0,sizeof(f));f.slot=Invalid;}memset(&witness,0,sizeof(witness));memset(&submittedWitness,0,sizeof(submittedWitness));for(auto &r:mifReceipts)r={};homeMifAccepted=rocMifAccepted=mifRejected=lastBuildFailure=0;schedule={};observed=count=reason=0;
        deferredUid=deferredFragment=phaseDeferrals=0;deferredFrame=Invalid;
        memset(&warmup,0,sizeof(warmup));warmup.slot=Invalid;warmupUid=warmupEventScope=0;warmupDone=false;stopReason=NoStop;
        ItlAwdl::peerTableReset(peerModel);peerNextId=0;peerLastNs=0;resourceSerial=t.serial;memcpy(peerLocal,source,6);
        qualificationStage=qualificationDeferrals=qualificationRefusals=0;
        nativeIdentity=false;generation=t.generation;dma=t.dmaEpoch;endNs=now+4000000000ULL;active=true;return true;
    }
    bool current(uint32_t g,uint64_t d,uint64_t now)const{return active && g==generation && d==dma && now<endNs;}
    bool observe(const uint8_t *wire,size_t bytes,uint32_t g,uint64_t d,uint32_t gp2,uint64_t now) {
        if(!current(g,d,now))return false;
        const bool accepted=model.observe(wire,bytes,g,gp2,now);
        if(accepted){
            ++observed;
            if(nativeIdentity && ItlAwdl::ingestAdvertisement(peerModel,peerLocal,wire,bytes,gp2,true)==ItlAwdl::IngestResult::Accepted){
                auto *p=ItlAwdl::peerTableFind(peerModel,wire+10);
                if(!p->diagnosticId){if(peerNextId==UINT32_MAX){reason=12;return false;}p->diagnosticId=++peerNextId;}
                peerLastNs=now;
            }
        }
        return accepted;
    }
    void recordWitness(const uint8_t *wire,size_t bytes,uint32_t gp2,uint64_t now,uint32_t uid,uint32_t fragment){
        memset(&witness,0,sizeof(witness));
        if(!wire || !bytes || bytes>sizeof(witness.wire))return;
        memcpy(witness.wire,wire,bytes);witness.bytes=uint32_t(bytes);witness.gp2=gp2;
        witness.atNs=now;witness.uid=uid;witness.fragment=fragment;
    }
    void captureWitness(uint32_t uid,uint32_t fragment,uint32_t gp2,bool requireReceive=true){
        memset(&submittedWitness,0,sizeof(submittedWitness));
        if(witness.bytes && (!requireReceive || (witness.uid==uid && witness.fragment==fragment && witness.gp2==gp2)))submittedWitness=witness;
        if(count){frames[count-1].witness=submittedWitness;frames[count-1].receiveRequired=requireReceive;}
    }
    void recordMif(const uint8_t *wire,size_t bytes,unsigned lane,unsigned reason,unsigned channel,unsigned index,uint32_t gp2,uint64_t now){
        if(!wire || !bytes)return;
        auto &r=mifReceipts[reason?2:lane==1?0:1];r={};r.bytes=uint32_t(bytes);r.copied=bytes<sizeof(r.wire)?uint32_t(bytes):sizeof(r.wire);
        memcpy(r.wire,wire,r.copied);r.lane=lane;r.reason=reason;r.channel=channel;r.index=index;r.gp2=gp2;r.atNs=now;
        auto &counter=reason?mifRejected:lane==1?homeMifAccepted:rocMifAccepted;if(counter!=UINT32_MAX)++counter;
    }
    bool build(uint32_t g,uint64_t d,uint32_t gp2,uint64_t before,uint64_t now,const uint8_t source[6],
               uint8_t *wire,size_t capacity,size_t &bytes,ItlAwdl::FixedControlView &proof,uint32_t *failure=nullptr) {
        bytes=0;lastBuildFailure=0;
        if(failure)*failure=0;
        auto reject=[this,failure](uint32_t code){lastBuildFailure=code;if(failure)*failure=code;return false;};
        if(!current(g,d,now))return reject(1);
        if(count>=Capacity)return reject(2);
        if(now<before || now-before>2000000ULL)return reject(3);
        if(endNs-now<ItlAwdl::kSelfControlHorizonNs)return reject(4);
        ItlAwdl::FixedControlView selected;if(!model.view(g,gp2,now,selected))return reject(5);
        if(!schedule.armed && !schedule.arm(g,now,endNs,selected.down))return reject(6);
        const auto kind=schedule.due(g,now,true);if(kind==ItlAwdl::BoundedControlSchedule::None)return reject(7);
        ItlAwdl::SelfControlInput input;memcpy(input.source,source,6);input.subtype=uint8_t(kind);
        input.sequence=uint16_t(count+1);input.generation=input.currentGeneration=g;
        input.epochGp2=input.nowGp2=gp2;input.epochHostNs=before+(now-before)/2;input.nowHostNs=now;input.leaseEndNs=endNs;
        if(nativeIdentity){
            ItlAwdl::SelfControlEvidence bounds;
            return (ItlAwdl::buildSelfControlAdvertisement(input,wire,capacity,bytes,bounds) &&
                model.build(g,gp2,now,input.subtype,input.sequence,wire,capacity,bytes,proof,radioChannel,wide80) &&
                !memcmp(wire+10,source,6) && ItlAwdl::appendNativeLinkAdvertisement(wire,capacity,bytes,radioChannel,ItlAwdl::NativeLinkMode::SharedListener,ht40,rxCaps)) || reject(8);
        }
        return ItlAwdl::buildFollowingPeriodicControl(input,model,wire,capacity,bytes,proof) || reject(8);
    }
    void resetWarmupAdmission(){deferredFrame=Invalid;deferredUid=deferredFragment=0;}
    bool deferWarmupToNextEvent(uint32_t uid,uint32_t fragment){
        if(deferredFrame!=count){
            deferredFrame=count;deferredUid=uid;deferredFragment=fragment;++phaseDeferrals;
        }
        // A later fragment of this event can be its last; wait for a new event's first fragment.
        return deferredUid==uid || fragment!=1;
    }
    bool publish(const uint8_t *wire,size_t bytes,const ItlAwdl::FixedControlView &proof,uint64_t now) {
        if(!wire || count>=Capacity || bytes>sizeof(frames[0].wire) || bytes<40 ||
           !schedule.publish(ItlAwdl::BoundedControlSchedule::Kind(wire[30]),generation,now,proof.down))return false;
        auto &f=frames[count++];memcpy(f.wire,wire,bytes);f.bytes=uint32_t(bytes);f.kind=wire[30];f.preparedNs=now;f.deferredUid=deferredUid;f.deferredFragment=deferredFragment;memcpy(f.syncSource,proof.source,6);f.sourceAgeUs=proof.sourceAgeUs;return true;
    }
    template<class Evidence> static void recordCompletion(Frame &f,const Evidence &e){
        f.eventScope=e.residencyEventScope;f.submissionFragment=e.residencyFragment;f.receiveRequired=e.residencyReceiveRequired;f.status=e.status;f.error=e.error;f.slot=e.owner.index;f.submittedNs=e.submittedNs;f.completedNs=e.completedNs;
        f.responseBytes=e.responseBytes<sizeof(f.response)?e.responseBytes:sizeof(f.response);
        memcpy(f.response,e.response,f.responseBytes);
    }
    template<class Evidence> bool validCompletion(const Frame &f,const Evidence &e)const{
        return e.frameBytes==f.bytes && e.owner.generation==generation && e.dma==dma &&
            e.submittedNs>=f.preparedNs && e.completedNs>=e.submittedNs && !e.owner.pending &&
            e.reclaimed==1 && !e.error && ((e.status&255)==1 || (e.status&255)==2);
    }
    bool beginWarmup(const uint8_t wire[40],uint64_t now){
        if(!active || count || warmup.bytes || !wire || now>=endNs)return false;
        memcpy(warmup.wire,wire,40);warmup.bytes=40;warmup.preparedNs=now;return true;
    }
    template<class Evidence> bool completeWarmup(const Evidence &e){
        if(warmup.bytes!=40 || warmupDone)return false;
        recordCompletion(warmup,e);warmupUid=e.residencyUid;warmupEventScope=e.residencyEventScope;warmup.witness=submittedWitness;
        warmupDone=validCompletion(warmup,e) && e.residencyEventScope==1 && e.residencyCompletion && !e.residencyRevoked;
        if(warmupDone){schedule={};resetWarmupAdmission();}
        return warmupDone;
    }
    template<class Evidence> bool complete(const Evidence &e) {
        if(!count || !schedule.pending)return false;auto &f=frames[count-1];
        recordCompletion(f,e);return schedule.complete(validCompletion(f,e));
    }
    bool close(){active=false;schedule.stop();if(!reason && (!schedule.psf || !schedule.mif || count<2 || schedule.completed!=count))reason=5;return !reason && count>=2 && schedule.completed==count;}
};
}
