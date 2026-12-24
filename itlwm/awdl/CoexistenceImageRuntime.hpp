// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "InitialImagePolicy.hpp"
#ifdef AIRPORT_VTD
// These calls observe the existing stop -> regular ALIVE path, with no I/O writes.
ItlP2p::CoexistenceObserver::ImageStamp ItlIwm::awdlCoexistImageStopped(uint32_t generation) {
    ItlP2p::CoexistenceObserver::ImageStamp stamp;
    if(!awdlProbeEnabled)return stamp;
    getMainCommandGate()->runAction([](OSObject *,void *arg0,void *arg1,void *arg2,void *)->IOReturn {
        auto h=static_cast<ItlIwm*>(arg0);
        if(h->awdlProbeEnabled && !h->dmaDetaching && h->com.sc_pcitag &&
           !(h->com.sc_pcitag->configRead16(kIOPCIConfigCommand)&kIOPCICommandBusMaster))
            *static_cast<ItlP2p::CoexistenceObserver::ImageStamp*>(arg1)=
                h->awdlCoexistResources.imageStopped(*static_cast<uint32_t*>(arg2),h->dmaEpoch);
        return kIOReturnSuccess;
    },this,&stamp,&generation);
    return stamp;
}
void ItlIwm::awdlCoexistImageReady(ItlP2p::CoexistenceObserver::ImageStamp stamp) {
    static_assert(IWM_DEVICE_FAMILY_9000==3 && IWM_NUM_MAC_INDEX_DRIVER==4 && IWM_NUM_PHY_CTX==3,"qualified managed resource ABI");
    if(!awdlProbeEnabled || !stamp.valid)return;
    getMainCommandGate()->runAction([](OSObject *,void *arg0,void *arg1,void *,void *)->IOReturn {
        auto h=static_cast<ItlIwm*>(arg0);
        if(h->awdlProbeEnabled && !h->dmaDetaching && h->com.sc_pcitag &&
           (h->com.sc_pcitag->configRead16(kIOPCIConfigCommand)&kIOPCICommandBusMaster) &&
           h->com.sc_uc_current==IWM_UCODE_TYPE_REGULAR && h->com.sc_uc.uc_ok && h->com.sc_uc.uc_intr &&
           !(h->com.sc_flags&IWM_FLAG_HW_ERR) &&
           h->awdlCoexistResources.imageReady(*static_cast<ItlP2p::CoexistenceObserver::ImageStamp*>(arg1),
               uint32_t(h->com.sc_generation),h->dmaEpoch)) {
            if(ItlP2p::qualifiedInitialImage(h->com.sc_pcitag->configRead16(kIOPCIConfigVendorID),
               h->com.sc_pcitag->configRead16(kIOPCIConfigDeviceID),h->com.sc_device_family,
               h->com.sc_fwver,sizeof(h->com.sc_fwver)))
                h->awdlCoexistResources.initializeInventory(*static_cast<ItlP2p::CoexistenceObserver::ImageStamp*>(arg1),
                    uint32_t(h->com.sc_generation),h->dmaEpoch);
            if(h->awdlCoexistResources.initialInventoryReady())
                h->awdlListenerStation.initialize(uint32_t(h->com.sc_generation),h->dmaEpoch);
            if(h->awdlProbeCounters)h->awdlProbeCounters->coexistence.publish(h->awdlCoexistResources.snapshot());
        }
        return kIOReturnSuccess;
    },this,&stamp);
}
#endif
