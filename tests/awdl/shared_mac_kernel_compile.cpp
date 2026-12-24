// SPDX-License-Identifier: GPL-2.0-or-later
#include <stddef.h>
#include <stdint.h>
#include "coexistence-native-abi.hpp"
#include "SharedMacRetirement.hpp"
#include "ListenerContextTrace.hpp"
#include "ListenerStationLease.hpp"
// Compile-only contract, no implementation, device or activation entry point.
struct KernelTransport {
    bool inGate();
    uint32_t generation();
    uint64_t dmaEpoch();
    ItlP2p::ResourceLedger &ledger();
    bool closeAdmission(const ItlP2p::SharedMacResources::Ticket &);
    bool noDataResources(const ItlP2p::SharedMacResources::Ticket &);
    ItlP2p::SharedReply restorePhy(const ItlP2p::SharedMacResources::Ticket &);
    ItlP2p::SharedReply restorePower(const ItlP2p::SharedMacResources::Ticket &);
    size_t bindingBytes();
    ItlP2p::SharedReply binding(const iwm_binding_cmd &,size_t);
    ItlP2p::SharedReply mac(const iwm_mac_ctx_cmd &);
};
template class ItlP2p::SharedMacRetirement<KernelTransport>;
ItlP2p::SharedMacResources::Ticket compileReservation(ItlP2p::SharedMacResources &r,
    const ItlP2p::ResourceLedger &l,uint32_t generation,uint64_t dmaEpoch) {
    return r.reserve(l,generation,dmaEpoch,0,1,1);
}

bool compileStationLease(ItlP2p::ListenerStationLease &p,const ItlP2p::SharedMacResources::Ticket &t){
    ItlP2p::ListenerStationLease::QueueWriter w(p,false);return bool(w)&&p.acquire(t,true);
}
