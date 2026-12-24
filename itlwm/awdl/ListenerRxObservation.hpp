// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "RawRxMetadata.hpp"
#include "ActionFrame.hpp"
namespace ItlP2p {
inline bool listenerManagementMode(uint32_t mode){return mode==4 || mode==6 || mode==9 || mode==10 || mode==11;}
// Role 6 uses a wildcard for P2P discovery. Native BSD unicast uses
// the AWDL BSSID carried by both the transmitted data and the peer reply.
inline bool listenerWildcardBssid(unsigned role,unsigned request){return role==6 && request!=14;}
struct ListenerRxCounts {
    uint64_t frames=0,valid=0,malformed=0,badStatus=0,awdl=0,quarantined=0,psf=0,mif=0;
    uint64_t psfChannels[256]={},mifChannels[256]={};
    uint32_t lastChannel=0,lastIndex=0,lastSubtype=0;uint8_t lastSource[6]={};
    uint64_t masks[256]={},indices[256]={},channels[256]={};
    static void add(uint64_t &v){if(v!=UINT64_MAX)++v;}
    void clear(){frames=valid=malformed=badStatus=awdl=quarantined=psf=mif=0;
        for(unsigned i=0;i<256;++i)masks[i]=indices[i]=channels[i]=psfChannels[i]=mifChannels[i]=0;
        lastChannel=lastIndex=lastSubtype=0;for(auto &b:lastSource)b=0;}
};
// Counts are evidence, never permission to route on an unverified MAC mask.
struct ListenerRxObservation {
    ListenerRxCounts baseline,during;
    uint32_t generation=0,mode=0,stopReason=0;
    uint64_t dma=0,startedNs=0,endedNs=0;
    uint8_t local[6]={};bool sampling=false,filterConfigured=false,qualified=false,nativeDataFilter=false;
    uint64_t nativeDataFrames=0,nativeCandidateFrames=0;
    bool nativeContextData(const ItlAwdl::RawRxMetadata &m,bool independent,unsigned mac,unsigned phy,unsigned channel=6) const {
        return nativeDataFilter && independent && m.api==2 && m.fcValid && (m.frameControl&0x0f)==8 &&
            m.channel==channel && (m.macPhyIndex&15)==(mac&255) && (m.macPhyIndex>>4)==(phy&255);
    }
    void reset(uint32_t g,uint64_t d){baseline.clear();during.clear();generation=g;dma=d;
        mode=stopReason=0;startedNs=endedNs=0;sampling=filterConfigured=qualified=nativeDataFilter=false;nativeDataFrames=nativeCandidateFrames=0;
        for(auto &v:local)v=0;}
    void prepare(uint32_t m,const uint8_t own[6],bool dataFilter=false) {
        nativeDataFilter=dataFilter;nativeDataFrames=nativeCandidateFrames=0;
        during.clear();mode=m;stopReason=0;startedNs=endedNs=0;sampling=false;filterConfigured=listenerManagementMode(m);
        for(unsigned i=0;i<6;++i)local[i]=own[i];
    }
    // Deliberately require wire shape/CRC/DS and AWDL BSSID plus own/group RA.
    // MAC masks are recorded only; zero/mixed masks never authorize delivery/drop.
    static bool awdlCandidate(const void *wire,size_t bytes,const ItlAwdl::RawRxMetadata &m,const uint8_t own[6]) {
        if(!wire || m.api!=2 || !m.descriptorValid || !m.lengthValid || !m.statusValid ||
           (m.status&3)!=3 || m.length<24 || bytes<48 || m.length>bytes-48)return false;
        const auto p=static_cast<const uint8_t*>(wire)+48;
        const unsigned type=p[0]&0xfc;
        if((p[0]&3) || (p[1]&3) || (type!=0xd0 && (p[0]&0x0c)!=8))return false;
        if((p[0]&0x0c)==8 && (p[0]&0x80) && m.length<26)return false;
        const uint8_t bssid[6]={0,0x25,0,0xff,0x94,0x73};bool ownRa=true;
        const bool reversed=(static_cast<const uint8_t*>(wire)[3]&0x40) && (p[0]&0x0c)==8 && (p[0]&0x80);
        for(unsigned i=0;i<6;++i){if(p[16+(reversed?5-i:i)]!=bssid[i])return false;if(p[4+i]!=own[i])ownRa=false;}
        return ownRa || (p[4]&1);
    }
    bool record(const void *wire,size_t bytes,const ItlAwdl::RawRxMetadata &m,bool owned) {
        auto &s=sampling&&owned?during:baseline;ListenerRxCounts::add(s.frames);
        if(m.api!=2 || !m.descriptorValid || !m.lengthValid || !m.statusValid){ListenerRxCounts::add(s.malformed);return false;}
        if((m.status&3)!=3){ListenerRxCounts::add(s.badStatus);return false;}
        ListenerRxCounts::add(s.valid);
        ListenerRxCounts::add(s.masks[m.macContext&255]);ListenerRxCounts::add(s.indices[m.macPhyIndex&255]);
        ListenerRxCounts::add(s.channels[m.channel&255]);
        const bool candidate=awdlCandidate(wire,bytes,m,local);
        if(candidate) {
            ListenerRxCounts::add(s.awdl);ItlAwdl::Summary summary={};
            const auto frame=static_cast<const uint8_t*>(wire)+48;
            if(ItlAwdl::inspect(frame,m.length,summary)==ItlAwdl::Result::Valid){
                ListenerRxCounts::add(summary.subtype==0?s.psf:s.mif);
                ListenerRxCounts::add(summary.subtype==0?s.psfChannels[m.channel&255]:s.mifChannels[m.channel&255]);
                s.lastChannel=m.channel;s.lastIndex=m.macPhyIndex;s.lastSubtype=summary.subtype;
                for(unsigned i=0;i<6;++i)s.lastSource[i]=frame[10+i];
            }
        }
        const bool drop=owned && filterConfigured && candidate;
        if(drop)ListenerRxCounts::add(s.quarantined);
        return drop;
    }
};
}
