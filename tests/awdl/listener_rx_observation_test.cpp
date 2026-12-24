// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <cstdio>
#include <cstring>
#include "ListenerRxObservation.hpp"
using namespace ItlP2p;
int main(){
    ListenerRxObservation o;o.reset(7,11);uint8_t local[6]={2,1,2,3,4,5};
    uint8_t wire[48+24]={};wire[0]=24;wire[12]=3;wire[34]=161;wire[35]=3;wire[7]=1;
    auto p=wire+48;p[0]=0x08;memcpy(p+4,local,6);
    const uint8_t bssid[6]={0,0x25,0,0xff,0x94,0x73};memcpy(p+16,bssid,6);
    auto meta=[&]{return ItlAwdl::decodeRawRx(wire,sizeof(wire),true);};
    o.prepare(3,local);o.sampling=true;
    assert(!o.record(wire,sizeof(wire),meta(),true)); // Zero-filter observation never changes routing.
    assert(o.during.valid==1 && o.during.awdl==1 && o.during.masks[3]==1 && !o.during.quarantined);
    o.prepare(4,local);o.sampling=true;
    assert(o.record(wire,sizeof(wire),meta(),true));
    wire[35]=0;assert(o.record(wire,sizeof(wire),meta(),true)); // Signature, never a zero MAC mask, justifies quarantine.
    assert(o.during.masks[0]==1 && o.during.quarantined==2);
    assert(!o.record(wire,sizeof(wire),meta(),false)); // No current lease: no RX behavior change.
    p[16]^=1;assert(!o.record(wire,sizeof(wire),meta(),true));p[16]^=1;
    p[1]=1;assert(!o.record(wire,sizeof(wire),meta(),true));p[1]=0;
    p[0]=0x80;assert(!o.record(wire,sizeof(wire),meta(),true)); // Ordinary AP beacon never consumed.
    p[0]=0xd0;assert(o.record(wire,sizeof(wire),meta(),true));
    p[4]=4;assert(!o.record(wire,sizeof(wire),meta(),true));p[4]=1;assert(o.record(wire,sizeof(wire),meta(),true));
    p[0]=0x88;assert(!o.record(wire,sizeof(wire),meta(),true)); // Truncated QoS header.
    uint8_t qos[48+26]={};memcpy(qos,wire,sizeof(wire));qos[0]=26;qos[3]=0x40;
    for(unsigned i=0;i<6;++i)qos[48+16+i]=bssid[5-i];
    assert(o.record(qos,sizeof(qos),ItlAwdl::decodeRawRx(qos,sizeof(qos),true),true));
    p[0]=0xd0;
    wire[12]=0;assert(!o.record(wire,sizeof(wire),meta(),true));wire[12]=3;
    wire[0]=25;assert(!o.record(wire,sizeof(wire),meta(),true));wire[0]=24;
    assert(!o.record(wire,10,ItlAwdl::decodeRawRx(wire,10,true),true));
    for(unsigned n=0;n<sizeof(wire);++n)assert(!ListenerRxObservation::awdlCandidate(wire,n,
        ItlAwdl::decodeRawRx(wire,n,true),local));
    o.during.valid=UINT64_MAX;wire[35]=255;o.record(wire,sizeof(wire),meta(),true);assert(o.during.valid==UINT64_MAX);
    // Real parser reuse distinguishes a vendor action envelope from a BSSID-only candidate.
    uint8_t action[48+40]={};action[0]=40;action[12]=3;action[34]=149;
    auto a=action+48;a[0]=0xd0;memcpy(a+4,local,6);memcpy(a+16,bssid,6);
    const uint8_t vendor[8]={127,0,0x17,0xf2,8,0x10,0,0};memcpy(a+24,vendor,8);
    o.prepare(6,local);o.sampling=true;
    assert(o.record(action,sizeof(action),ItlAwdl::decodeRawRx(action,sizeof(action),true),true));
    assert(o.during.psf==1 && !o.during.mif && o.during.channels[149]==1 && o.during.psfChannels[149]==1);
    a[30]=3;assert(o.record(action,sizeof(action),ItlAwdl::decodeRawRx(action,sizeof(action),true),true));
    assert(o.during.psf==1 && o.during.mif==1 && o.during.mifChannels[149]==1 && o.during.lastChannel==149 && o.during.lastSubtype==3);
    a[29]=0xff;o.record(action,sizeof(action),ItlAwdl::decodeRawRx(action,sizeof(action),true),true);
    assert(o.during.psf==1 && o.during.mif==1 && o.during.awdl==3);
    o.reset(8,12);assert(!o.sampling && !o.filterConfigured && !o.qualified && !o.during.frames && !o.baseline.frames);
    puts("PASS listener RX: bounded MQ parser reuse, mask histograms, observe-only identity, ownership-gated AWDL quarantine, STA beacon/DS preservation, short/CRC rejection and reset");
}
