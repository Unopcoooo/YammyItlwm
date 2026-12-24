// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cerrno>
#include "coexistence-native-abi.hpp"
#include "CoexistenceObservation.hpp"
#include "SharedMacResources.hpp"
#include "ListenerContextTrace.hpp"
#include "ListenerStationLease.hpp"
struct OSObject {};
using IOReturn=int;
constexpr IOReturn kIOReturnSuccess=0;
constexpr unsigned kIOPCIConfigCommand=4,kIOPCICommandBusMaster=4;
constexpr unsigned kIOPCIConfigVendorID=0,kIOPCIConfigDeviceID=2;
static void *current_thread(){return reinterpret_cast<void*>(uintptr_t(123));}
struct ItlIwm {
    bool awdlProbeEnabled=true,dmaDetaching=false;
    struct Loop {bool gated=true;bool inGate(){return gated;}}loop;
    struct Pci {unsigned command=0,vendor=0,device=0;
        unsigned configRead16(unsigned at){return at==kIOPCIConfigVendorID?vendor:at==kIOPCIConfigDeviceID?device:command;}}pci;
    struct Gate {
        template<class F> int runAction(F f,void *a=nullptr,void *b=nullptr,void *c=nullptr,void *d=nullptr) {
            return f(nullptr,a,b,c,d);
        }
    }gate;
    struct Com {uint32_t sc_generation=7;int cmdqid=0;Pci *sc_pcitag=nullptr;
        int sc_device_family=IWM_DEVICE_FAMILY_9000;
        char sc_fwver[32]="46.7e3e4b69.0";
        iwm_ucode_type sc_uc_current=IWM_UCODE_TYPE_REGULAR;
        struct Uc {bool uc_ok=false,uc_intr=false;}sc_uc;
        unsigned sc_flags=0;
        struct Dma {void *vaddr=nullptr;}sched_dma;
        struct Ring {void *desc=nullptr,*cmd=nullptr;int queued=0,cur=0,read=0,tail=0;
        struct Data {void *m=nullptr,*in=nullptr;bool commandPending=false;}data[IWM_TX_RING_COUNT];}txq[IWM_MAX_QUEUES];}com;
    uint64_t dmaEpoch=11;
    struct Counters {ItlP2p::CoexistenceSnapshot coexistence;}counters;
    Counters *awdlProbeCounters=&counters;
    ItlP2p::CoexistenceObserver awdlCoexistResources;
    ItlP2p::ResourceAck awdlCoexistAcks;
    ItlP2p::SharedMacResources awdlSharedMacResources;
    ItlP2p::ListenerContextTrace awdlListenerContextTrace;
    ItlP2p::ListenerStationLease awdlListenerStation;
    bool awdlListenerStationCommandAllowed(const iwm_host_cmd *);
    bool awdlListenerQueueOwner(int,int,int,int,int,int);
    bool awdlSharedNativeCurrent(){return false;}
    struct {bool retuning=false;ItlP2p::SharedMacResources::Ticket ticket;}awdlSharedNative;
    bool scanQuiet=true;
    bool awdlSharedScanQuiet(){return scanQuiet;}
    bool stationReady=true;
    struct Exclusive {bool ownsRadio=false;}awdlIbssExclusive;
    ItlIwm(){com.sc_pcitag=&pci;}
    Loop *getMainWorkLoop(){return &loop;}
    Gate *getMainCommandGate(){return &gate;}
    void awdlCoexistResourceInvalidate();
    ItlP2p::CoexistenceObserver::Token awdlCoexistResourceBegin(const iwm_host_cmd *,uint32_t=ItlP2p::Invalid,uint32_t=ItlP2p::Invalid);
    void awdlCoexistResourceAck(const iwm_rx_packet *,size_t);
    ItlP2p::CoexistenceObserver::ImageStamp awdlCoexistImageStopped(uint32_t);
    void awdlCoexistImageReady(ItlP2p::CoexistenceObserver::ImageStamp);
    void awdlCoexistResourceFinish(const ItlP2p::CoexistenceObserver::Token &,const iwm_host_cmd *,int);
    bool awdlSharedCommandAllowed(const iwm_host_cmd *);
    void awdlSharedHardwareStopped();
    bool awdlSharedReserveMac(unsigned,uint32_t,unsigned,ItlP2p::SharedMacResources::Ticket &,uint32_t role=4);
    bool awdlSharedReleaseMac(const ItlP2p::SharedMacResources::Ticket &);
    void awdlSharedInventoryPreflight();
};
#include "CoexistenceObservationRuntime.hpp"
#include "CoexistenceImageRuntime.hpp"
struct ItlIbssExclusiveTransport {
    ItlIwm *h;
    bool administrativelyUp() const {return h->stationReady;}
    bool associatedAndAuthorized() const {return h->stationReady;}
};
#include "SharedMacRuntime.hpp"
static void exercise(uint32_t profileRole) {
    ItlIwm h;h.awdlCoexistResourceInvalidate();
    iwm_binding_cmd body={};body.id_and_color=0x100;body.action=1;body.phy=0x200;
    body.macs[0]=0x300;body.macs[1]=body.macs[2]=ItlP2p::Invalid;
    alignas(iwm_rx_packet) uint8_t bytes[sizeof(iwm_rx_packet)+sizeof(iwm_cmd_response)]={};
    auto pkt=reinterpret_cast<iwm_rx_packet*>(bytes);
    pkt->len_n_flags=sizeof(iwm_cmd_header)+sizeof(iwm_cmd_response);
    iwm_host_cmd cmd={};cmd.id=IWM_BINDING_CONTEXT_CMD;cmd.len[0]=sizeof(body);cmd.data[0]=&body;
    cmd.flags=IWM_CMD_WANT_RESP;cmd.resp_pkt=pkt;cmd.resp_pkt_len=sizeof(bytes);
    const auto prior=cmd;const auto original=body;
    auto t=h.awdlCoexistResourceBegin(&cmd);h.awdlCoexistResourceFinish(t,&cmd,0);
    assert(h.awdlCoexistResources.binding(0).known);
    assert(!memcmp(&prior,&cmd,sizeof(cmd)) && !memcmp(&original,&body,sizeof(body)));
    for(unsigned failure=0;failure<7;++failure) {
        h.awdlCoexistResourceInvalidate();cmd=prior;memset(bytes,0,sizeof(bytes));
        pkt->len_n_flags=sizeof(iwm_cmd_header)+sizeof(iwm_cmd_response);
        int error=0;
        switch(failure) {
        case 0:error=EWOULDBLOCK;break;
        case 1:cmd.flags|=IWM_CMD_ASYNC;break;
        case 2:cmd.resp_pkt=nullptr;break;
        case 3:pkt->hdr.flags=IWM_CMD_FAILED_MSK;break;
        case 4:pkt->len_n_flags=sizeof(iwm_cmd_header)+2;break;
        case 5:cmd.resp_pkt_len=sizeof(iwm_rx_packet);break;
        case 6:{uint32_t status=1;memcpy(pkt->data,&status,sizeof(status));break;}
        }
        const auto saved=cmd;t=h.awdlCoexistResourceBegin(&cmd);
        h.awdlCoexistResourceFinish(t,&cmd,error);
        assert(!h.awdlCoexistResources.binding(0).known);
        assert(!memcmp(&saved,&cmd,sizeof(cmd)));
    }
    h.awdlCoexistResourceInvalidate();cmd=prior;t=h.awdlCoexistResourceBegin(&cmd);
    ++h.dmaEpoch;h.awdlCoexistResourceFinish(t,&cmd,ENXIO);
    assert(!h.awdlCoexistResources.binding(0).known);
    h.awdlCoexistResourceInvalidate();cmd=prior;cmd.len[0]=7;
    assert(!h.awdlCoexistResourceBegin(&cmd).receipt.valid());
    cmd=prior;cmd.len[1]=1;assert(!h.awdlCoexistResourceBegin(&cmd).receipt.valid());
    cmd=prior;cmd.id=0x91;assert(!h.awdlCoexistResourceBegin(&cmd).receipt.valid());
    cmd=prior;h.loop.gated=false;assert(!h.awdlCoexistResourceBegin(&cmd).receipt.valid());
    h.loop.gated=true;h.awdlProbeEnabled=false;assert(!h.awdlCoexistResourceBegin(&cmd).receipt.valid());
    h.awdlProbeEnabled=true;h.dmaDetaching=true;assert(!h.awdlCoexistResourceBegin(&cmd).receipt.valid());
    // Real RX-boundary evidence is separate from native send()==0.
    for(unsigned failure=0;failure<12;++failure) {
        h.dmaDetaching=false;h.awdlCoexistResourceInvalidate();
        iwm_mac_ctx_cmd mac={};mac.id_and_color=1;mac.action=1;mac.mac_type=4;mac.tsf_id=1;
        cmd={};cmd.id=IWM_MAC_CONTEXT_CMD;cmd.len[0]=sizeof(mac);cmd.data[0]=&mac;
        if(failure==9)cmd.flags=IWM_CMD_ASYNC;
        t=h.awdlCoexistResourceBegin(&cmd,0,3);
        uint8_t raw[sizeof(iwm_rx_packet)+4]={};auto ack=reinterpret_cast<iwm_rx_packet*>(raw);
        ack->len_n_flags=sizeof(iwm_cmd_header);ack->hdr.code=IWM_MAC_CONTEXT_CMD;ack->hdr.idx=3;
        size_t length=sizeof(iwm_rx_packet);h.com.txq[0].data[3].commandPending=true;
        if(failure==1)ack->hdr.code=IWM_PHY_CONTEXT_CMD;
        if(failure==2)ack->hdr.qid=128;
        if(failure==3)ack->hdr.idx=4;
        if(failure==4)ack->hdr.flags=IWM_CMD_FAILED_MSK;
        if(failure==5)length=1;
        if(failure==6){length+=4;ack->len_n_flags+=4;}
        if(failure==10)h.com.txq[0].data[3].commandPending=false;
        h.awdlCoexistResourceAck(ack,length);
        if(failure==7)h.awdlCoexistResourceAck(ack,length);
        if(failure==8)++h.dmaEpoch;
        h.awdlCoexistResourceFinish(t,&cmd,failure==11?EWOULDBLOCK:0);
        const auto observed=h.awdlCoexistResources.snapshot();
        assert(observed.v[ItlP2p::CoexistenceSnapshot::MacAuthoritativeMask]==(failure==0?2u:0u));
        assert(cmd.data[0]==&mac && cmd.len[0]==sizeof(mac));
    }
    h.awdlCoexistResourceInvalidate();h.pci.command=0;
    auto image=h.awdlCoexistImageStopped(h.com.sc_generation);assert(image.valid);
    h.pci.command=kIOPCICommandBusMaster;h.com.sc_uc.uc_ok=h.com.sc_uc.uc_intr=true;
    h.awdlCoexistImageReady(image);
    auto observation=h.awdlCoexistResources.snapshot();
    assert(observation.v[ItlP2p::CoexistenceSnapshot::ImageStartupWitnessed]==1);
    assert(observation.v[ItlP2p::CoexistenceSnapshot::MacUnknown]==15); // No invented free inventory.
    for(unsigned failure=0;failure<8;++failure) {
        h.awdlCoexistResourceInvalidate();h.pci.command=0;image=h.awdlCoexistImageStopped(h.com.sc_generation);
        h.pci.command=kIOPCICommandBusMaster;
        if(failure==0)h.com.sc_uc.uc_ok=false;
        if(failure==1)h.com.sc_flags=IWM_FLAG_HW_ERR;
        if(failure==2)h.com.sc_uc_current=IWM_UCODE_TYPE_INIT;
        if(failure==3)++h.dmaEpoch;
        if(failure==4)++h.com.sc_generation;
        if(failure==5)h.pci.command=0;
        if(failure==6)h.com.sc_uc.uc_intr=false;
        if(failure==7)h.dmaDetaching=true;
        h.awdlCoexistImageReady(image);
        assert(h.awdlCoexistResources.snapshot().v[ItlP2p::CoexistenceSnapshot::ImageStartupWitnessed]==0);
        h.com.sc_uc.uc_ok=h.com.sc_uc.uc_intr=true;h.com.sc_flags=0;
        h.com.sc_uc_current=IWM_UCODE_TYPE_REGULAR;h.dmaDetaching=false;
    }
    // Actual shared-runtime adapter, with synthetic authoritative inventory only.
    ItlIwm shared;assert(shared.awdlSharedCommandAllowed(nullptr));shared.awdlCoexistResourceInvalidate();
    auto apply=[&](const ItlP2p::ResourceCommand &c) {
        auto receipt=shared.awdlCoexistResources.begin(c,shared.com.sc_generation,shared.dmaEpoch);
        assert(receipt.receipt.valid());assert(shared.awdlCoexistResources.finish(receipt,shared.com.sc_generation,
            shared.dmaEpoch,ItlP2p::Completion::StatusAccepted));
    };
    ItlP2p::ResourceCommand c;c.action=1;c.context=0;c.channel=6;apply(c);
    c=ItlP2p::ResourceCommand();c.kind=ItlP2p::ResourceKind::Mac;c.action=3;
    for(unsigned i=0;i<4;++i){c.context=i;apply(c);}
    c.context=0;c.action=1;c.role=5;c.tsf=0;apply(c);
    c=ItlP2p::ResourceCommand();c.kind=ItlP2p::ResourceKind::Binding;c.action=3;c.phy=0;
    for(unsigned i=0;i<3;++i){c.context=i;apply(c);}
    c.context=0;c.action=1;c.macs[0]=0;apply(c);
    auto lease=shared.awdlSharedMacResources.reserve(shared.awdlCoexistResources.view(),7,11,0,0x101,1);
    assert(lease.valid() && !shared.awdlSharedCommandAllowed(nullptr));
    iwm_mac_ctx_cmd local={};local.id_and_color=0x101;local.action=1;local.mac_type=4;local.tsf_id=1;
    cmd={};cmd.id=IWM_MAC_CONTEXT_CMD;cmd.len[0]=sizeof(local);cmd.data[0]=&local;const auto unchanged=cmd;
    assert(!shared.awdlSharedCommandAllowed(&cmd));
    {
        ItlP2p::SharedMacResources::CommandScope authority(shared.awdlSharedMacResources,lease,
            shared.awdlCoexistResources.view(),7,11,uintptr_t(current_thread()));assert(authority);
        assert(shared.awdlSharedCommandAllowed(&cmd) && !memcmp(&unchanged,&cmd,sizeof(cmd)));
        shared.loop.gated=false;assert(!shared.awdlSharedCommandAllowed(&cmd));shared.loop.gated=true;
        cmd.len[1]=1;assert(!shared.awdlSharedCommandAllowed(&cmd));cmd=unchanged;
        cmd.id=0x98;assert(!shared.awdlSharedCommandAllowed(&cmd));cmd=unchanged;
        shared.pci.command=kIOPCICommandBusMaster;shared.awdlSharedHardwareStopped();
        assert(shared.awdlSharedMacResources.owns(lease));
        shared.pci.command=0;++shared.dmaEpoch;shared.awdlCoexistResourceInvalidate();
        shared.awdlSharedHardwareStopped();assert(!shared.awdlSharedMacResources.owns(lease));
        assert(!shared.awdlSharedCommandAllowed(&cmd)); // Stale owner cannot use the new image.
    }
    assert(!shared.awdlSharedMacResources.protectedResources() && shared.awdlSharedCommandAllowed(&cmd));
    // Qualified initial-image provider and real bookkeeping request/preflight adapter.
    ItlIwm initial;initial.pci.vendor=0x8086;initial.pci.device=0xa370;
    initial.awdlCoexistResourceInvalidate();auto start=initial.awdlCoexistImageStopped(7);
    initial.pci.command=kIOPCICommandBusMaster;initial.com.sc_uc.uc_ok=initial.com.sc_uc.uc_intr=true;
    initial.awdlCoexistImageReady(start);
    assert(initial.awdlCoexistResources.snapshot().v[ItlP2p::CoexistenceSnapshot::MacInitialAbsentMask]==15);
    ItlP2p::SharedMacResources::Ticket request;
    assert(!initial.awdlSharedReserveMac(0,1,1,request)); // No established STA Binding yet.
    auto observe=[&](ItlP2p::ResourceCommand c,ItlP2p::Completion proof) {
        auto t=initial.awdlCoexistResources.begin(c,7,11);assert(t.receipt.valid());
        assert(initial.awdlCoexistResources.finish(t,7,11,proof));
    };
    c=ItlP2p::ResourceCommand();c.context=0;c.action=1;c.channel=36;observe(c,ItlP2p::Completion::FirmwareAck);
    c=ItlP2p::ResourceCommand();c.kind=ItlP2p::ResourceKind::Mac;c.context=0;c.action=1;c.role=5;c.tsf=0;
    observe(c,ItlP2p::Completion::FirmwareAck);
    c=ItlP2p::ResourceCommand();c.kind=ItlP2p::ResourceKind::Binding;c.context=0;c.phy=0;c.action=1;c.macs[0]=0;
    observe(c,ItlP2p::Completion::StatusAccepted);
    const auto before=initial.awdlCoexistResources.snapshot();initial.awdlSharedInventoryPreflight();
    const auto after=initial.awdlCoexistResources.snapshot();
    assert(after.v[ItlP2p::CoexistenceSnapshot::ResourcePreflightResult]==1 &&
           after.v[ItlP2p::CoexistenceSnapshot::ResourcePreflightCount]==1);
    assert(before.v[ItlP2p::CoexistenceSnapshot::Submitted]==after.v[ItlP2p::CoexistenceSnapshot::Submitted]);
    assert(!initial.awdlSharedMacResources.protectedResources());
    for(unsigned i=0;i<8;++i) {
        assert(initial.awdlSharedReserveMac(0,1,1,request) && request.valid());
        const auto serial=request.serial;assert(!initial.awdlSharedReserveMac(0,1,1,request));
        assert(request.serial==serial && initial.awdlSharedMacResources.owns(request));
        assert(initial.awdlSharedReleaseMac(request));
    }
    initial.stationReady=false;assert(!initial.awdlSharedReserveMac(0,1,1,request));initial.stationReady=true;
    initial.awdlIbssExclusive.ownsRadio=true;assert(!initial.awdlSharedReserveMac(0,1,1,request));
    initial.awdlIbssExclusive.ownsRadio=false;
    // Actual C9 native admission uses a qualified station2/queue2 lease, not only a function return.
    iwm_phy_context_cmd_uhb own={};own.id_and_color=htole32(1);own.action=htole32(1);own.ci.channel=htole32(1);own.ci.band=1;
    uint32_t detail=0;assert(ItlP2p::decodeResourceWire(8,&own,sizeof(own),c,detail));observe(c,ItlP2p::Completion::FirmwareAck);
    auto dt=initial.awdlSharedMacResources.reserveSeparate(initial.awdlCoexistResources.view(),7,11,0,1,1,1,1,profileRole);assert(dt.valid());
    initial.awdlListenerContextTrace.state.ticket=dt;assert(initial.awdlListenerStation.pristine(7,11));
    // Real central guard and raw completion hooks for the device-wide policy lease.
    auto &powerTrace=initial.awdlListenerContextTrace;assert(powerTrace.power.acquire(dt));
    iwm_device_power_cmd pc={};iwm_host_cmd pcommand={};pcommand.id=IWM_POWER_TABLE_CMD;pcommand.data[0]=&pc;pcommand.len[0]=sizeof(pc);
    powerTrace.count=1;powerTrace.active=0;auto &pr=powerTrace.commands[0];pr={};pr.command=IWM_POWER_TABLE_CMD;pr.length=4;
    pr.generationBefore=pr.generationAfter=7;pr.dmaBefore=pr.dmaAfter=11;
    assert(!initial.awdlSharedCommandAllowed(&pcommand)); // Foreign writers cannot override even with flags0.
    assert(!initial.awdlSharedReleaseMac(dt));
    {
      ItlP2p::SharedMacResources::CommandScope scope(initial.awdlSharedMacResources,dt,initial.awdlCoexistResources.view(),7,11,uintptr_t(current_thread()));assert(scope);
      assert(initial.awdlSharedCommandAllowed(&pcommand));
      pc.flags=1;assert(!initial.awdlSharedCommandAllowed(&pcommand));pc.flags=0;
      pc.reserved=1;assert(!initial.awdlSharedCommandAllowed(&pcommand));pc.reserved=0;
      pcommand.flags=IWM_CMD_ASYNC;assert(!initial.awdlSharedCommandAllowed(&pcommand));pcommand.flags=0;
      initial.awdlCoexistResourceBegin(&pcommand,0,19);assert(pr.slot==19);
      iwm_rx_packet ack={};ack.len_n_flags=htole32(4);ack.hdr.code=IWM_POWER_TABLE_CMD;ack.hdr.idx=19;
      initial.awdlCoexistResourceAck(&ack,sizeof(ack));assert(!pr.responseCount);
      initial.com.txq[0].data[19].commandPending=true;
      initial.awdlCoexistResourceAck(&ack,sizeof(ack));assert(ItlP2p::listenerPowerReply(pr,dt));
      powerTrace.power.applied(dt,ItlP2p::SharedReply::Accepted);
      assert(!initial.awdlSharedCommandAllowed(&pcommand)); // No second command while Active.
      initial.awdlCoexistResourceAck(&ack,sizeof(ack));assert(!ItlP2p::listenerPowerReply(pr,dt));
    }
    initial.awdlSharedHardwareStopped();assert(powerTrace.power.held()); // Bus master still enabled, old epoch.
    assert(powerTrace.power.beginRestore(dt,1));
    assert(powerTrace.power.restored(dt,ItlP2p::SharedReply::Accepted,1)==ItlP2p::SharedReply::Accepted);
    assert(initial.awdlListenerStation.acquire(dt,true));
    iwm_add_sta_cmd add={};const auto addBytes=ItlP2p::listenerStation(add,dt,true);
    iwm_host_cmd scmd={};scmd.id=IWM_ADD_STA;scmd.data[0]=&add;scmd.len[0]=addBytes;scmd.flags=IWM_CMD_WANT_RESP;
    auto &tr=initial.awdlListenerContextTrace;tr.count=1;tr.active=0;tr.commands[0]={};tr.commands[0].command=IWM_ADD_STA;
    tr.commands[0].length=addBytes;tr.commands[0].flags=scmd.flags;memcpy(tr.commands[0].payload,&add,addBytes);
    assert(!initial.awdlSharedCommandAllowed(&scmd));
    {
      ItlP2p::SharedMacResources::CommandScope scope(initial.awdlSharedMacResources,dt,initial.awdlCoexistResources.view(),7,11,uintptr_t(current_thread()));assert(scope);
      assert(!initial.awdlSharedCommandAllowed(&scmd)); // Referenced MAC/Binding must actually exist.
      c=ItlP2p::ResourceCommand();c.kind=ItlP2p::ResourceKind::Mac;c.context=1;c.action=1;c.role=profileRole;c.tsf=1;observe(c,ItlP2p::Completion::FirmwareAck);
      c=ItlP2p::ResourceCommand();c.kind=ItlP2p::ResourceKind::Binding;c.context=1;c.phy=1;c.action=1;c.lmac=dt.lmac;c.macs[0]=1;observe(c,ItlP2p::Completion::StatusAccepted);
      assert(initial.awdlSharedCommandAllowed(&scmd));
      auto prior=scmd;scmd.flags=0;assert(!initial.awdlSharedCommandAllowed(&scmd));scmd=prior;
      add.sta_id=0;assert(!initial.awdlSharedCommandAllowed(&scmd));add.sta_id=2;
      add.tfd_queue_msk=4;assert(!initial.awdlSharedCommandAllowed(&scmd));add.tfd_queue_msk=0;
      initial.awdlCoexistResourceBegin(&scmd,0,4);assert(tr.commands[0].slot==4);
      initial.awdlCoexistResourceBegin(&scmd,0,9);assert(tr.commands[0].slot==4); // No diagnostic overwrite across waits.
      iwm_scd_txq_cfg_cmd queue={};queue.sta_id=2;queue.scd_queue=2;scmd={};scmd.id=IWM_SCD_QUEUE_CFG;scmd.data[0]=&queue;scmd.len[0]=sizeof(queue);
      assert(!initial.awdlSharedCommandAllowed(&scmd));
      tr.action=profileRole==6?11:8;tr.commands[0]={};auto enable=ItlP2p::listenerQueueCommand(true,profileRole);
      tr.commands[0].command=IWM_SCD_QUEUE_CFG;tr.commands[0].length=sizeof(enable);memcpy(tr.commands[0].payload,&enable,sizeof(enable));
      initial.com.txq[2].desc=initial.com.txq[2].cmd=initial.com.sched_dma.vaddr=reinterpret_cast<void*>(1);
      assert(!initial.awdlListenerQueueOwner(2,2,enable.tx_fifo,1,8,0));
      assert(!initial.awdlListenerQueueOwner(2,2,profileRole==6?1:3,0,8,0));
      assert(initial.awdlListenerQueueOwner(2,2,enable.tx_fifo,0,8,0));
      assert(initial.awdlListenerStation.queueEvidence()==1);
      scmd.data[0]=&enable;assert(initial.awdlSharedCommandAllowed(&scmd));
      {ItlP2p::ListenerStationLease::QueueWriter owner(initial.awdlListenerStation,true,true);assert(owner);}
      initial.awdlListenerStation.finishQueue(dt,true,true);
      iwm_mac_ctx_cmd rm={};rm.id_and_color=1;rm.action=3;scmd={};scmd.id=IWM_MAC_CONTEXT_CMD;scmd.len[0]=sizeof(rm);scmd.data[0]=&rm;
      assert(!initial.awdlSharedCommandAllowed(&scmd)); // Station must retire before MAC.
    }
    // Ordinary STA removal does not own the listener queue. Only station 2
    // must wait for that queue to retire.
    iwm_rm_sta_cmd removeStation={};iwm_host_cmd removeCommand={};
    removeCommand.id=IWM_REMOVE_STA;removeCommand.data[0]=&removeStation;removeCommand.len[0]=sizeof(removeStation);
    assert(initial.awdlSharedCommandAllowed(&removeCommand));
    removeStation.sta_id=2;assert(!initial.awdlSharedCommandAllowed(&removeCommand));
    // The real shared command guard must protect the leased event MAC and queue.
    initial.awdlListenerStation.completed(dt,true,true);
    if(profileRole==6){
      auto &station=initial.awdlListenerStation;
      auto &native=initial.awdlSharedNative;
      native.ticket=dt;native.retuning=true;tr.action=14;
      iwm_binding_cmd binding={};binding.id_and_color=htole32(dt.binding);binding.action=htole32(3);
      binding.phy=htole32(dt.phy);binding.lmac_id=htole32(dt.lmac);
      for(auto &mac:binding.macs)mac=htole32(ItlP2p::Invalid);
      iwm_host_cmd cmd={};cmd.id=IWM_BINDING_CONTEXT_CMD;cmd.data[0]=&binding;cmd.len[0]=sizeof(binding);cmd.flags=IWM_CMD_WANT_RESP;
      auto &record=tr.commands[0];record={};record.command=cmd.id;record.length=sizeof(binding);record.flags=cmd.flags;
      memcpy(record.payload,&binding,sizeof(binding));
      {
        ItlP2p::SharedMacResources::CommandScope scope(initial.awdlSharedMacResources,dt,initial.awdlCoexistResources.view(),7,11,uintptr_t(current_thread()));assert(scope);
        assert(!initial.awdlSharedCommandAllowed(&cmd)); // C125: the station and queue are still live.
        assert(station.beginQueue(dt));station.finishQueue(dt,false,true);
        assert(!initial.awdlSharedCommandAllowed(&cmd)); // Confirmed queue shutdown alone is insufficient.
        station.completed(dt,false,true);
        assert(station.suspended(dt) && initial.awdlSharedCommandAllowed(&cmd));
        initial.scanQuiet=false;assert(!initial.awdlSharedCommandAllowed(&cmd));initial.scanQuiet=true;
        record.flags=0;assert(!initial.awdlSharedCommandAllowed(&cmd));record.flags=cmd.flags;
        native.retuning=false;assert(!initial.awdlSharedCommandAllowed(&cmd));native.retuning=true;
        {ItlP2p::ListenerStationLease::QueueWriter other(station,true);assert(!other);}
        assert(station.setupQueueReady(dt) && station.beginQueue(dt));station.finishQueue(dt,true,true);
        assert(!initial.awdlSharedCommandAllowed(&cmd));
      }
      native.retuning=false;tr.action=11;
      station.completed(dt,true,true);
    }
    auto &residency=tr.residency;assert(residency.reset(dt) && residency.beginAdd(dt,123,1000));
    iwm_host_cmd te={};te.id=IWM_TIME_EVENT_CMD;te.flags=IWM_CMD_WANT_RESP;
    te.data[0]=residency.events[0].add;te.len[0]=36;
    assert(!initial.awdlSharedCommandAllowed(&te));
    uint8_t foreignTe[36];memcpy(foreignTe,te.data[0],36);foreignTe[0]=0;te.data[0]=foreignTe;
    assert(initial.awdlSharedCommandAllowed(&te));te.data[0]=residency.events[0].add;
    {
      ItlP2p::SharedMacResources::CommandScope scope(initial.awdlSharedMacResources,dt,initial.awdlCoexistResources.view(),7,11,123);assert(scope);
      assert(initial.awdlSharedCommandAllowed(&te));te.flags=0;assert(!initial.awdlSharedCommandAllowed(&te));te.flags=IWM_CMD_WANT_RESP;
      initial.awdlCoexistResourceBegin(&te,0,20);assert(residency.events[0].addReceipt.slot==20);
      uint8_t raw[24]={};ItlP2p::ListenerTimeEvent::word(raw,20);raw[4]=IWM_TIME_EVENT_CMD;raw[6]=20;
      ItlP2p::ListenerTimeEvent::word(raw+8,1);ItlP2p::ListenerTimeEvent::word(raw+12,9);
      ItlP2p::ListenerTimeEvent::word(raw+16,88);ItlP2p::ListenerTimeEvent::word(raw+20,dt.mac);
      initial.com.txq[0].data[20].commandPending=true;
      initial.awdlCoexistResourceAck(reinterpret_cast<iwm_rx_packet*>(raw),24);
      assert(residency.finish(0,reinterpret_cast<iwm_rx_packet*>(raw),24,7,11));
    }
    uint8_t endEvent[24]={};ItlP2p::ListenerTimeEvent::word(endEvent+8,88);
    ItlP2p::ListenerTimeEvent::word(endEvent+12,dt.mac);ItlP2p::ListenerTimeEvent::word(endEvent+16,2);
    assert(residency.notify(endEvent,24,7,11,2000));residency.events[0].endWhilePending=1;
    assert(residency.beginFlush(dt,123));iwm_host_cmd flush={};flush.id=IWM_TXPATH_FLUSH;
    flush.data[0]=residency.events[0].flush;flush.len[0]=8;
    assert(!initial.awdlSharedCommandAllowed(&flush));
    {
      ItlP2p::SharedMacResources::CommandScope scope(initial.awdlSharedMacResources,dt,initial.awdlCoexistResources.view(),7,11,123);assert(scope);
      assert(initial.awdlSharedCommandAllowed(&flush));residency.events[0].flush[0]=8;
      // Even the owner cannot expand the frozen queue2-only command.
      assert(!initial.awdlSharedCommandAllowed(&flush));residency.events[0].flush[0]=4;
    }
    residency.finishFlush(5,7,11);assert(initial.awdlListenerStation.blocks(dt));
    initial.awdlListenerStation.finishQueue(dt,false,true);
    initial.awdlListenerStation.completed(dt,false,true);assert(initial.awdlListenerStation.release(dt,true));
    assert(powerTrace.power.acquire(dt));powerTrace.power.applied(dt,ItlP2p::SharedReply::Unknown);
    initial.awdlCoexistResourceInvalidate();assert(powerTrace.power.held());
    initial.pci.command=0;initial.awdlSharedHardwareStopped();assert(powerTrace.power.held());
    ++initial.dmaEpoch;++initial.com.sc_generation;initial.awdlSharedHardwareStopped();
    assert(!powerTrace.power.held() && !initial.awdlSharedMacResources.protectedResources());
    assert(!initial.awdlSharedReserveMac(0,1,1,request));
    // Native publication/ACK hooks record GET_CURRENT without changing resource inventory.
    ItlIwm queryHal;auto &permission=queryHal.awdlListenerContextTrace.permission;
    assert(permission.arm(123,7,11,true,100,16));
    iwm_mcc_update_cmd query={};query.mcc=htole16(0x5a5a);query.source_id=16;
    iwm_host_cmd queryCmd={};queryCmd.id=IWM_MCC_UPDATE_CMD;queryCmd.flags=IWM_CMD_WANT_RESP;
    queryCmd.data[0]=&query;queryCmd.len[0]=sizeof(query);
    assert(queryHal.awdlSharedCommandAllowed(&queryCmd));
    query.source_id=5;assert(!queryHal.awdlSharedCommandAllowed(&queryCmd));query.source_id=16;
    auto token=queryHal.awdlCoexistResourceBegin(&queryCmd,0,17);
    assert(!token.receipt.valid() && permission.slot==17);
    alignas(iwm_rx_packet) uint8_t mccReply[sizeof(iwm_rx_packet)+sizeof(iwm_mcc_update_resp_v3)+51*4]={};
    auto reply=reinterpret_cast<iwm_rx_packet*>(mccReply);reply->len_n_flags=htole32(sizeof(mccReply)-4);
    reply->hdr.code=IWM_MCC_UPDATE_CMD;reply->hdr.qid=0;reply->hdr.idx=17;
    reply->data[0]=1;reply->data[12]=51;queryHal.com.txq[0].data[17].commandPending=true;
    queryHal.awdlCoexistResourceAck(reply,sizeof(mccReply));
    assert(permission.finish(0,7,11,200,16,true));assert(permission.responseBytes==sizeof(mccReply));
    puts("PASS actual IWM observation adapter: original native ABI, response/error/async gates, DMA invalidation, malformed commands, unchanged native payload/flags/response");
}

int main(){exercise(2);exercise(6);}
