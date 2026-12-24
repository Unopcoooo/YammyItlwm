// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "DataFrames.hpp"

namespace ItlAwdl {
struct RxBaRequest {
    uint16_t ssn=0,window=0;
    uint8_t token=0;
    bool pending=false,remove=false,adding=false;
    bool same(const RxBaRequest &b)const {
        return token==b.token && ssn==b.ssn && window==b.window;
    }
};

static_assert(sizeof(RxBaRequest)==8,"RX BA request fits existing lane and early-dialog storage");

inline bool rxBaAnswer(const uint8_t *f,size_t n) {
    return f && n==33 && f[0]==0xd0 && !f[1] && f[24]==3 && f[25]==1 &&
        dataUnicast(f+4) && dataUnicast(f+10) && dataLe16(f+27)==0 &&
        (dataLe16(f+29)&3)==2 && ((dataLe16(f+29)>>2)&15)<8 &&
        (dataLe16(f+29)>>6)>0 && (dataLe16(f+29)>>6)<=64 && !dataLe16(f+31);
}

inline bool txBaRequest(const uint8_t *f,size_t n) {
    return f && n==33 && f[0]==0xd0 && !f[1] && f[24]==3 && !f[25] &&
        dataUnicast(f+4) && dataUnicast(f+10) && f[26] &&
        dataLe16(f+27)==(64*64+2) && !dataLe16(f+29) && !(f[31]&15);
}
enum RxDelbaReason : uint8_t { SetupRequired=38, BaTimeout=39 };
inline bool rxBaDelba(const uint8_t *f,size_t n){
    return f && n==30 && f[0]==0xd0 && !f[1] && f[24]==3 && f[25]==2 &&
        dataUnicast(f+4) && dataUnicast(f+10) && !(dataLe16(f+26)&0x8fff) &&
        (dataLe16(f+28)==SetupRequired || dataLe16(f+28)==BaTimeout);
}
// Originator DELBA, restricted to the upload queue (TID 0).
inline bool txBaClose(const uint8_t *f,size_t n){
    return f && n==30 && f[0]==0xd0 && !f[1] && f[24]==3 && f[25]==2 &&
        dataUnicast(f+4) && dataUnicast(f+10) && dataLe16(f+26)==0x0800 && dataLe16(f+28)==BaTimeout;
}
inline bool baControl(const uint8_t *f,size_t n){return txBaClose(f,n) || rxBaAnswer(f,n) || txBaRequest(f,n) || rxBaDelba(f,n);}
struct PeerTxBa {
    static constexpr unsigned FirstDoorbell=4, MaxInFlight=64;
    // API 46 reports a 64-bit BA. Keep half of the ledger available to
    // append behind a partially acknowledged burst without reusing its DMA.
    static constexpr unsigned LiveDepth=MaxInFlight/2;
    enum Phase { Idle, Waiting, Agreed, Ready, Closed, Configuring, NeedDisable, Disabling, Refused } phase=Idle;
    bool queueEnabled=false,awaitingRenewedBatch=false;
    uint8_t wideTableChannel=0,wideTableMax=0;
    uint8_t token=0,attempts=0;
    uint16_t next=0,window=0,rate=0;
    uint64_t lastAttempt=0,lastUse=0;
    uint16_t timeoutTu=0;
    uint32_t refusedAtMs=0;
    static constexpr uint32_t RefusalRestMs=20000;
    uint8_t withheld=0;
    // Track the end of a known missed burst in this dialog only. A sequence
    // gap alone says nothing about whether the recipient is still delivering.
    uint64_t gapAt=0;
    uint32_t gapPorts=0;
    uint16_t gapNext=0;
    bool closingGap=false;
    void rememberGap(uint64_t now,uint32_t ports){
        if(phase==Ready && queueEnabled){gapAt=now;gapPorts=ports;gapNext=next;}
    }
    bool gapStalled(uint64_t now,uint32_t ports,uint64_t progress,uint32_t outstanding,uint64_t grace)const{
        const unsigned distance=(next-gapNext)&4095;
        return ready(now) && queueEnabled && !closingGap && gapAt && gapPorts==ports && window==64 &&
            distance>=window*3u/4 && distance<window && outstanding>=16384 && outstanding<0x80000000u &&
            now>=gapAt && now-gapAt>=grace && now-gapAt<4*grace &&
            progress && now>=progress && now-progress>=grace;
    }
    unsigned supplyLimit()const{const unsigned limit=MaxInFlight-withheld;return window<limit?window:limit;}
    // Retired members still occupy their bitmap and DMA slots, but no longer
    // consume the learned live credit. Never exceed the negotiated window.
    unsigned postingLimit(unsigned retired)const{
        const unsigned cap=window<MaxInFlight?window:MaxInFlight;
        const unsigned credit=supplyLimit()<LiveDepth?supplyLimit():LiveDepth;
        return retired>=cap || credit>=cap-retired?cap:retired+credit;
    }
    bool shortRefillAllowed(unsigned pending)const{
        // After an overrun, avoid piling a second short-lifetime burst
        // behind descriptors that have yet to return any BA progress.
        return !withheld || pending<2*FirstDoorbell;
    }
    // A clean rolling batch may finish beyond its initial live credit.
    void finishSupply(unsigned submitted,unsigned missed,bool clean,unsigned retired=0){
        if(missed && submitted>FirstDoorbell){
            // Only the outstanding suffix competes for time at the end of a
            // rolling refill. Bound a single reduction to one doorbell group
            // beyond the old response, even if only a short suffix remained.
            const unsigned live=retired<submitted?submitted-retired:submitted;
            const unsigned delivered=live>missed?live-missed:0;
            const unsigned previous=submitted>missed?submitted-missed:0;
            const unsigned base=previous<supplyLimit()?previous:supplyLimit();
            const unsigned floor=base>FirstDoorbell?base-FirstDoorbell:0;
            unsigned fit=delivered>floor?delivered:floor;
            // A short end-of-visit batch never exercised the whole live
            // credit. For a partial miss in a single doorbell of refills,
            // debit one group rather than pricing the next full visit at
            // the size of this suffix. Repeated misses still converge.
            if(submitted<=2*FirstDoorbell && missed<submitted && !retired){
                const unsigned credit=postingLimit(0);
                if(credit>submitted && credit-FirstDoorbell>fit)fit=credit-FirstDoorbell;
            }
            if(fit<supplyLimit())withheld=uint8_t(MaxInFlight-(fit<FirstDoorbell?FirstDoorbell:fit));
        }else if(!missed && clean && withheld && submitted>=supplyLimit() && supplyLimit()<window){
            const unsigned gain=retired>=FirstDoorbell?FirstDoorbell:1;
            withheld=uint8_t(withheld>gain?withheld-gain:0);
        }
    }
    bool commandPending()const{return phase==Configuring || phase==Disabling;}
    bool ready(uint64_t now)const{
        return phase==Ready && (!timeoutTu || (now>=lastUse && now-lastUse<uint64_t(timeoutTu)*1024000));
    }
    static constexpr unsigned AttemptsPerDialog=3;
    bool requestDue(uint64_t now,uint64_t cooldown)const{
        if(phase==Idle)return true;
        if(phase==Refused)return int32_t(uint32_t(now/1000000)-refusedAtMs)>=int32_t(RefusalRestMs);
        if(phase!=Waiting || now<lastAttempt)return false;
        return now-lastAttempt>=(attempts>=AttemptsPerDialog?cooldown:250000000ULL);
    }
    // The selected upload need not be the head of the shared BSD queue.
    // A late response wins over retries, even within the same visit.
    bool serviceAtOpening(uint64_t now,uint64_t cooldown)const{
        return phase==Agreed || phase==NeedDisable || requestDue(now,cooldown);
    }
    void request(uint8_t (&f)[33],const uint8_t *peer,const uint8_t *local,unsigned slot,uint64_t now){
        gapAt=0;closingGap=false;
        if(phase==Idle || phase==Refused || attempts>=AttemptsPerDialog){attempts=0;if(!++token)++token;next=uint16_t((next&0xf00)|(slot&255));phase=Waiting;}
        ++attempts;lastAttempt=now;
        memset(f,0,sizeof(f));f[0]=0xd0;memcpy(f+4,peer,6);memcpy(f+10,local,6);
        const uint8_t bssid[]={0,0x25,0,0xff,0x94,0x73};memcpy(f+16,bssid,6);
        f[24]=3;f[26]=token;f[27]=2;f[28]=16;f[31]=uint8_t(next<<4);f[32]=uint8_t(next>>4);
    }
    bool owns(const uint8_t *f,size_t n)const {
        return phase==Waiting && txBaRequest(f,n) && f[26]==token && (dataLe16(f+31)>>4)==next;
    }
    bool matchesAnswer(const uint8_t *f,size_t n)const{
        return phase==Waiting && attempts && n>=33 && f[25]==1 && f[26]==token && !(dataLe16(f+29)&0x3c);
    }
    void observe(const uint8_t *f,size_t n,uint32_t nowMs=0){
        if(f[25]==2 && n>=30 && !(dataLe16(f+26)&0xf800)){
            // Only a fully installed queue can be reused. A setup interrupted by DELBA must retire.
            if(phase==Ready)phase=NeedDisable;
            else if(phase==Agreed)phase=Idle;
            else if(phase==Configuring)phase=Closed;
            return;
        }
        if(!matchesAnswer(f,n))return;
        const unsigned params=dataLe16(f+29);
        const unsigned offered=params>>6;
        window=(!offered || offered>64)?64:uint16_t(offered);
        timeoutTu=dataLe16(f+31);lastUse=lastAttempt;
        if(!dataLe16(f+27) && (params&2) && window>=2)phase=Agreed;
        else{phase=Refused;refusedAtMs=nowMs;}
    }
};

struct PeerRxBaWindow {
    static constexpr unsigned Capacity=kRxBaWindowCapacity, WireMax=48+kAwdlDataMax+12;
    // Indexed by the low six bits of the 12-bit sequence, independent of negotiated size.
    struct Slot {uint64_t at;uint16_t bytes;uint8_t wire[WireMax];};
    Slot slots[Capacity];
    uint64_t present=0;
    RxBaRequest request;
    unsigned head=0,id=127;uint32_t answerVisit=UINT32_MAX,modelEpoch=0;
    bool installed=false,offered=false,seenSequence=false;
    uint64_t lastActivityNs=0,closeStartedNs=0,lastCloseTryNs=0;
    unsigned closeTries=0;
    static void buildDelba(uint8_t (&f)[30],const uint8_t *peer,const uint8_t *local,unsigned tid,RxDelbaReason reason=BaTimeout){
        memset(f,0,sizeof(f));f[0]=0xd0;memcpy(f+4,peer,6);memcpy(f+10,local,6);
        const uint8_t bssid[]={0,0x25,0,0xff,0x94,0x73};memcpy(f+16,bssid,6);
        f[24]=3;f[25]=2;f[27]=uint8_t(tid<<4);f[28]=reason;
    }
    void buildAnswer(uint8_t (&f)[33],const uint8_t *peer,const uint8_t *local,unsigned tid)const {
        memset(f,0,sizeof(f));f[0]=0xd0;memcpy(f+4,peer,6);memcpy(f+10,local,6);
        const uint8_t bssid[]={0,0x25,0,0xff,0x94,0x73};memcpy(f+16,bssid,6);
        f[24]=3;f[25]=1;f[26]=request.token;
        const unsigned p=2|(tid<<2)|(request.window<<6);
        f[29]=uint8_t(p);f[30]=uint8_t(p>>8);
    }
    bool ownsAnswer(const uint8_t *f,size_t n)const {
        return installed && rxBaAnswer(f,n) && f[26]==request.token && dataLe16(f+29)>>6==request.window;
    }
    static unsigned distance(unsigned a,unsigned b){return (b-a)&4095;}
    template<class Deliver> void advance(unsigned next,Deliver deliver) {
        const unsigned count=distance(head,next);
        if(count>=2048)return;
        for(unsigned i=0;i<count && present && i<Capacity;++i){
            const unsigned index=(head+i)%Capacity;const auto bit=uint64_t(1)<<index;
            if(present&bit){present&=~bit;deliver(slots[index].wire,slots[index].bytes);}
        }
        head=next;
    }
    template<class Deliver> void consecutive(Deliver deliver) {
        while(present&(uint64_t(1)<<(head%Capacity)))advance((head+1)&4095,deliver);
    }
    template<class Deliver> void bar(unsigned next,Deliver deliver){
        if(distance(head,next)>=2048)return;
        advance(next,deliver);
        consecutive(deliver);
    }
    template<class Deliver> void expire(uint64_t now,uint64_t timeout,Deliver deliver,unsigned credit=Capacity) {
        unsigned release=0;
        for(unsigned i=0;present && i<request.window;++i){
            unsigned idx=(head+i)%Capacity;
            if(!(present&(uint64_t(1)<<idx)))continue;
            // Each new run must age past its own preceding hole.
            if((!release || i!=release) && (now<slots[idx].at || now-slots[idx].at<timeout))break;
            release=i+1;
        }
        if(!release)return;
        // Leave a complete consecutive run buffered if it cannot fit. An ordinary
        // RX interrupt may release a buffered head before the next BSD pump.
        unsigned steps=0;
        for(unsigned i=0;i<release && credit;++i){
            if(!(present&(uint64_t(1)<<((head+i)%Capacity))))continue;
            --credit;
            if(i+1==release || !(present&(uint64_t(1)<<((head+i+1)%Capacity))))steps=i+1;
        }
        if(steps)advance((head+steps)&4095,deliver);
    }
    template<class Deliver> void receive(unsigned sn,unsigned nssn,const uint8_t *wire,unsigned bytes,
                                        uint64_t now,Deliver deliver){
        if(!bytes || bytes>WireMax || !request.window || request.window>Capacity)return;
        unsigned delta=distance(head,sn);
        if(delta>=2048)return;
        if(delta>=request.window)advance((sn+1-request.window)&4095,deliver);
        if(sn==head){deliver(wire,bytes);head=(head+1)&4095;}
        else{
            unsigned index=sn%Capacity;auto bit=uint64_t(1)<<index;
            if(!(present&bit)){auto &s=slots[index];s.at=now;s.bytes=uint16_t(bytes);memcpy(s.wire,wire,bytes);present|=bit;}
        }
        advance(nssn,deliver);consecutive(deliver);
    }
};
}
