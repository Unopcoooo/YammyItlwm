// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Retain the BSD owner across gate sleeps; pointer equality then cannot hide reuse.
struct ItlSharedEndpoint {
    OSObject *owner=nullptr;uint8_t local[6]={};bool required=false;
    explicit ItlSharedEndpoint(bool pin):required(pin){
        const auto &p=ItlAwdl::gDataPort;
        if(pin && p.owner && !p.releasePending && ItlAwdl::dataUnicast(p.registeredLocal)){
            owner=p.owner;owner->retain();memcpy(local,p.registeredLocal,6);
        }
    }
    ~ItlSharedEndpoint(){if(owner)owner->release();}
    ItlSharedEndpoint(const ItlSharedEndpoint &)=delete;
    ItlSharedEndpoint &operator=(const ItlSharedEndpoint &)=delete;
    bool current()const{
        if(!required)return true;
        const auto &p=ItlAwdl::gDataPort;
        return owner && p.owner==owner && !p.releasePending && !memcmp(local,p.registeredLocal,6) &&
            !p.nativeSession && !p.tx.enabled && p.tx.empty() && !p.hardware.pending &&
            !p.linkUp && !p.linkBusy && !p.linkDownPending;
    }
};
