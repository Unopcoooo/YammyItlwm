// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "NativeUmi.hpp"

#ifdef AIRPORT_VTD
extern bool ItlSharedNativeUmiStatus(OSObject *,ItlIwm *,uint64_t,const uint8_t [6],bool);
#endif

struct NativeUmiFlight {
    ItlIwm *owner = nullptr;
    bool pending = false, flight = false;
    uint8_t peer[6] = {};
    uint16_t length = 0;
    uint8_t payload[ItlAwdl::kNativeUmiPayloadMax] = {};
    uint64_t deadlineNs = 0, sharedEpoch = 0;
    uint32_t statusPosted = 0, statusRejected = 0, lastFirmwareStatus = 0, lastChannel = 0, lastUid = 0;
    void staged(uint32_t channel,uint32_t uid) {
        ++submitted;
        lastChannel=channel;
        lastUid=uid;
    }
    void clear() {
        pending = flight = false;
        length = 0;
        deadlineNs = sharedEpoch = 0;
    }
    bool waiting(ItlIwm *hal,uint64_t epoch) const {
        return owner == hal && pending && sharedEpoch == epoch && epoch != 0;
    }
    bool frameMatches(const uint8_t *frame,size_t bytes) const {
        return pending && flight && length && frame && bytes == 40u + length &&
            !memcmp(frame + 4,peer,6) && !memcmp(frame + 40,payload,length);
    }
    uint32_t entries = 0, queued = 0, submitted = 0, completed = 0, failed = 0, dropped = 0;
    uint32_t lastReason = 0;
    uint8_t lastKind = 0;
};

static NativeUmiFlight gItlNativeUmi;

void ItlIwm::awdlNativeUmiPublish() {
    auto *c = getController();
    if (!c) return;
    c->setProperty("AWDLNativeUmiQueued", gItlNativeUmi.queued, 32);
    c->setProperty("AWDLNativeUmiSubmitted", gItlNativeUmi.submitted, 32);
    c->setProperty("AWDLNativeUmiCompleted", gItlNativeUmi.completed, 32);
    c->setProperty("AWDLNativeUmiFailed", gItlNativeUmi.failed, 32);
    c->setProperty("AWDLNativeUmiDropped", gItlNativeUmi.dropped, 32);
    c->setProperty("AWDLNativeUmiEntries", gItlNativeUmi.entries, 32);
    c->setProperty("AWDLNativeUmiLastKind", gItlNativeUmi.lastKind, 8);
    c->setProperty("AWDLNativeUmiLastReason", gItlNativeUmi.lastReason, 32);
    c->setProperty("AWDLNativeUmiPending", gItlNativeUmi.pending);
    c->setProperty("AWDLNativeUmiFlight", gItlNativeUmi.flight);
    c->setProperty("AWDLNativeUmiStatusPosted", gItlNativeUmi.statusPosted, 32);
    c->setProperty("AWDLNativeUmiStatusRejected", gItlNativeUmi.statusRejected, 32);
    c->setProperty("AWDLNativeUmiLastChannel", gItlNativeUmi.lastChannel, 32);
    c->setProperty("AWDLNativeUmiLastUid", gItlNativeUmi.lastUid, 32);
    c->setProperty("AWDLNativeUmiLastFirmwareStatus", gItlNativeUmi.lastFirmwareStatus, 32);
    if (gItlNativeUmi.length)
        c->setProperty("AWDLNativeUmiPeer", gItlNativeUmi.peer, 6);
}

static void itlNativeUmiQuiesce(ItlIwm *hal) {
    if (!hal || gItlNativeUmi.owner != hal) return;
    if (gItlNativeUmi.pending || gItlNativeUmi.flight) ++gItlNativeUmi.dropped;
    gItlNativeUmi.clear();
    hal->awdlNativeUmiPublish();
}

#ifdef AIRPORT_VTD
// Called by the shared worker only. PeerManager may submit its next request during postMessage.
static void itlSharedUmiFinish(OSObject *controller,ItlIwm *hal,uint64_t epoch,uint32_t token,bool submitted,bool acked,uint32_t status) {
    auto &u=gItlNativeUmi;
    if (!u.waiting(hal,epoch) || u.queued!=token) return;
    uint8_t peer[6];
    memcpy(peer,u.peer,sizeof(peer));
    if (submitted) {
        if (acked) ++u.completed; else ++u.failed;
    } else ++u.dropped;
    u.lastFirmwareStatus=status;
    u.clear();
    if (ItlSharedNativeUmiStatus(controller,hal,epoch,peer,submitted && acked)) ++u.statusPosted;
    else ++u.statusRejected;
    hal->awdlNativeUmiPublish();
}
#endif

IOReturn ItlIwm::awdlNativeUmiRequest(const uint8_t peer[6], const uint8_t *payload,
                                     size_t length, uint8_t kind) {
    ++gItlNativeUmi.entries;
    gItlNativeUmi.lastKind = kind;
    auto reject = [this](uint32_t reason) {
        gItlNativeUmi.lastReason = reason;
        awdlNativeUmiPublish();
        return reason == 7 ? kIOReturnBusy : kIOReturnNotReady;
    };
    if (!getMainWorkLoop() || !getMainWorkLoop()->inGate()) return reject(1);
    if (dmaDetaching) return reject(2);
    const bool discovery = awdlDiscoveryEnabled && awdlNativeDiscovery.open &&
        !awdlNativeDiscovery.closed;
    uint64_t sharedEpoch = 0;
#ifdef AIRPORT_VTD
    if (awdlSharedNative.active) {
        if (!awdlSharedNative.systemManaged || awdlSharedNative.stopping || !awdlSharedNativeRoleReady(true,true) ||
            !awdlNativeDiscovery.open || awdlNativeDiscovery.closed || awdlSharedNative.epoch!=awdlNativeDiscovery.epoch)
            return reject(3);
        sharedEpoch=awdlSharedNative.epoch;
    }
#endif
    if (!sharedEpoch && !awdlAuxTxEnabled && !discovery) return reject(3);
    if (!ItlAwdl::nativeUmiUnicast(peer)) return reject(4);
    if (!ItlAwdl::nativeUmiPayload(payload, length)) return reject(5);
    if (!sharedEpoch && !awdlNativeSyncRoleConfirmed()) return reject(6);
    if (gItlNativeUmi.pending || gItlNativeUmi.flight) return reject(7);
    gItlNativeUmi.owner = this;
    gItlNativeUmi.sharedEpoch = sharedEpoch;
    gItlNativeUmi.pending = true;
    gItlNativeUmi.flight = false;
    memcpy(gItlNativeUmi.peer, peer, 6);
    memcpy(gItlNativeUmi.payload, payload, length);
    gItlNativeUmi.length = uint16_t(length);
    uint64_t uptime = 0, now = 0;
    clock_get_uptime(&uptime);
    absolutetime_to_nanoseconds(uptime, &now);
    gItlNativeUmi.deadlineNs = now + 5000000000ULL;
    ++gItlNativeUmi.queued;
    gItlNativeUmi.lastReason = 8;
    awdlNativeUmiPublish();
#ifdef AIRPORT_VTD
    if (sharedEpoch) {
        getMainCommandGate()->commandWakeup(&awdlListenerContextTrace.control,false);
        return kIOReturnSuccess;
    }
#endif
    // The native caller runs in the command gate. Try the current AW now;
    // if the AUX slot is busy, the existing timer retries from flush/tick.
    awdlAuxTxStart();
    if (gItlNativeUmi.pending)
        getMainCommandGate()->commandWakeup(&awdlIbssWorkPending, false);
    return kIOReturnSuccess;
}
