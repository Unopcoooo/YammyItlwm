// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <cstring>
#include <vector>
#include "coexistence-native-abi.hpp"
#include "ListenerContextTrace.hpp"
#include "RawRxMetadata.hpp"
#define nitems(x) (sizeof(x)/sizeof((x)[0]))
#define IWM_DEVICE_SYSTEM_TIME_REG 0
#include "SharedMacRetirement.hpp"
#include "SharedNativeDiscovery.hpp"
namespace ItlIbss { constexpr unsigned kListenerBulkLifetimeUs=4000; }

using Reply=ItlP2p::SharedReply;
using Lane=ItlP2p::ListenerContextTrace::PeerLane;
static void *itlSharedManagementTx=nullptr;
static uint64_t itlAwdlRocNowNs(){return 1000;}
#define isset(x, y) ((void)(y),(x)!=0)
#define IWM_SCD_CFG_ENABLE_QUEUE 1
struct Hal {
    ItlP2p::ListenerContextTrace awdlListenerContextTrace;
    struct : ItlAwdl::SharedNativeDiscovery {
        ItlP2p::SharedMacResources::Ticket ticket;
        uint8_t otherPublished[6]={2,9,8,7,6,5};
        bool systemManaged=true,recent=true,published=true,wide80=false;unsigned radioChannel=149;
        uint8_t transferPeer[6]={2,1,2,3,4,5};
        ItlAwdl::ObservedPeerCapabilities transferHt;
        uint8_t local[6]={2,8,7,6,5,4};
        unsigned dataVisitDelay(const uint8_t*,unsigned,uint64_t,unsigned,uint32_t * =nullptr,
                                const ItlAwdl::NativeDiscoverySession::Packet * =nullptr,bool=false,
                                const ItlAwdl::NativeDiscoverySession * =nullptr,bool=false)const{return 0;}
        unsigned uploadBaVisitDelay(const ItlAwdl::NativeDiscoverySession&,const uint8_t*,unsigned,uint64_t)const{return 0;}
        bool transferRecent(uint64_t)const{return recent;}
        bool pairAtHead=true;
        bool queuedUploadPair(const ItlAwdl::NativeDiscoverySession&,uint64_t,bool,bool,unsigned)const{return pairAtHead;}
        bool peerReady(const ItlAwdl::NativeDiscoverySession&,const uint8_t *p)const{return published && p && (!memcmp(p,transferPeer,6) || !memcmp(p,otherPublished,6));}
    } awdlSharedNative;
    struct {
        struct {void *desc=nullptr,*cmd=nullptr;unsigned cur=0,tail=0,queued=0;} txq[IWM_MAX_QUEUES];
        struct {void *vaddr=nullptr;} sched_dma;
        struct {uint8_t ic_sup_mcs[1]={255};} sc_ic;
        unsigned sc_ucode_api=1,sc_rx_ba_sessions=0;struct {unsigned baid=127;}sc_rxba_data[32];
    } com;
    struct {bool confirmedPresent(const ItlP2p::SharedMacResources::Ticket&)const{return true;}}awdlListenerStation;
    std::vector<uint32_t> orderedModels;
    void awdlSharedNativeOrdered(const void*,size_t,const ItlAwdl::RawRxMetadata&,uint32_t model=0){orderedModels.push_back(model);}
    int iwm_fw_valid_tx_ant(void*){return 3;}
    bool iwm_nic_lock(void*){return true;}void iwm_nic_unlock(void*){}
    unsigned iwm_read_prph(void*,unsigned){return 100;}
    ItlAwdl::NativeDiscoverySession awdlNativeDiscovery;
    bool awdlSharedNativeRoleReady()const{return true;}
    bool awdlIbssPeerActive()const{return false;}
};
struct Probe {
    Hal *h;
    struct Command {unsigned id,sta,queue;};
    std::vector<Command> commands;
    unsigned failAt=0,baStatus=0x8301;Reply baReply=Reply::Accepted;
    Reply failure=Reply::Unknown;bool rejectQuality=false,ackDelba=true;
    Reply renewReply=Reply::Accepted;bool delbaWhileEnabling=false;
    const uint8_t *requestDuringAdd=nullptr;bool endDuringAdd=false;
    ItlAwdl::ListenerRxCaps listenerRxCaps(unsigned ch,bool wide)const{
        ItlAwdl::ListenerRxCaps caps;
        if(wide && ch==149){caps.rxMap=0xfffa;caps.txMap=0xfffa;caps.ampdu=0x13;}
        return caps;
    }
    bool queueIdle()const{return true;}
    bool stationCurrent()const{return true;}
    bool managementTrial(const uint8_t *f,size_t n){assert(h->awdlListenerContextTrace.peerLane.controlCurrent(f,n,3));h->awdlListenerContextTrace.management.status=1;h->awdlListenerContextTrace.management.submittedNs=99;return !ItlAwdl::rxBaDelba(f,n) || ackDelba;}
    void releaseControl(){}
    Reply send(unsigned id,const void *wire,size_t length,uint32_t *status=nullptr){
        unsigned sta=0,queue=0;
        if(id==IWM_LQ_CMD){
            const auto &lq=*static_cast<const iwm_lq_cmd*>(wire);
            assert(length==sizeof(lq) && lq.sta_id==5 && lq.single_stream_ant_msk==1 && lq.dual_stream_ant_msk==3);
            const auto &ba=h->awdlListenerContextTrace.peerLane.txBa;
            assert(lq.agg_frame_cnt_limit==(rejectQuality?8:63) && lq.agg_time_limit==4000);
            if(ba.wideTableChannel){
                const unsigned top=rejectQuality?7:9;
                const unsigned ht=top-3;
                assert(ba.wideTableMax==top && lq.mimo_delim==ht);
                for(unsigned i=0;i<ht;++i)assert(le32toh(lq.rs_table[i])==0x0400d010u+top-i);
                assert(lq.rs_table[ht]==lq.rs_table[ht+1] && (lq.rs_table[ht]&0x100));
                assert(lq.rs_table[ht+2]==((1u<<14)|13));
            }else assert(lq.rs_table[0]==lq.rs_table[1] && (lq.rs_table[0]&0x100));
            assert(lq.rs_table[15]==((1u<<14)|13));
            assert(!servicePeerTxBa(1000) && !retirePeerLane());
            commands.push_back({id,5,0});return rejectQuality?Reply::Unknown:Reply::Accepted;
        }
        if(id==IWM_MAC_CONTEXT_CMD){
            auto &f=h->awdlListenerContextTrace.peerLane.filter;
            iwm_host_cmd cmd={};cmd.id=id;cmd.data[0]=wire;cmd.len[0]=length;
            assert(f.permits(&cmd));
            auto image=*static_cast<const iwm_mac_ctx_cmd*>(wire);image.ofdm_rates^=1;
            cmd.data[0]=&image;assert(!f.permits(&cmd));
            commands.push_back({id,0,0});return Reply::Accepted;
        }else if(id==IWM_SCD_QUEUE_CFG){
            auto &q=*static_cast<const iwm_scd_txq_cfg_cmd*>(wire);
            if(q.scd_queue==19){
                assert(length==sizeof(q) && q.tid==0 && q.sta_id==5 && (!q.enable || (q.aggregate && q.window==64)));
                commands.push_back({id,5,19});return Reply::Accepted;
            }
            assert(length==sizeof(q) && q.tid==8 && q.scd_queue==18 && q.sta_id==5);
            if(q.enable)assert(q.window==64 && q.tx_fifo==1 && q.ssn==255);
            sta=q.sta_id;queue=q.scd_queue;
        }else if(id==IWM_ADD_STA){
            auto &s=*static_cast<const iwm_add_sta_cmd*>(wire);
            if(s.add_modify==IWM_STA_MODE_MODIFY){
                if(s.modify_mask==(IWM_STA_MODIFY_QUEUES|IWM_STA_MODIFY_TID_DISABLE_TX)){
                    assert(s.sta_id==5 && s.tid_disable_tx==0xfffe && s.tfd_queue_msk==((1u<<18)|(1u<<19)));
                    commands.push_back({id,5,19});return Reply::Accepted;
                }
                assert(s.sta_id==5 && s.mac_id_n_color==1 && !s.tfd_queue_msk);
                if(s.modify_mask==IWM_STA_MODIFY_TID_DISABLE_TX){
                    auto &ba=h->awdlListenerContextTrace.peerLane.txBa;
                    assert(ba.commandPending() && ba.queueEnabled);
                    assert(s.tid_disable_tx==(ba.phase==ba.Disabling?0xffff:0xfffe));
                    assert(!servicePeerTxBa(1000) && !retirePeerLane());
                    if(delbaWhileEnabling){
                        uint8_t end[30]={};memcpy(end+16,"\x00\x25\x00\xff\x94\x73",6);
                        end[25]=2;ba.observe(end,sizeof(end));
                    }
                    commands.push_back({id,5,19});return renewReply;
                }
                if(s.modify_mask==IWM_STA_MODIFY_ADD_BA_TID){
                    assert(status && s.rx_ba_window==64);*status=baStatus;
                    auto &lane=h->awdlListenerContextTrace.peerLane;
                    if(endDuringAdd){
                        uint8_t end[30]={0xd0};end[24]=3;end[25]=2;end[27]=8;
                        memcpy(end+4,h->awdlSharedNative.local,6);memcpy(end+10,lane.address,6);
                        lane.observeBa(end,sizeof(end),h->awdlSharedNative.local,lane.serial);endDuringAdd=false;
                    }
                    if(requestDuringAdd){
                        lane.observeBa(requestDuringAdd,33,h->awdlSharedNative.local,lane.serial,true,0);
                        requestDuringAdd=nullptr;
                    }
                }
                else assert(s.modify_mask==IWM_STA_MODIFY_REMOVE_BA_TID);
                commands.push_back({id,s.sta_id,0});return baReply;
            }
            assert(length==sizeof(s) && s.mac_id_n_color==1 && s.tfd_queue_msk==(1u<<18) && s.sta_id==5);
            if(h->awdlSharedNative.wide80){
                assert((s.station_flags&IWM_STA_FLG_FAT_EN_MSK)==IWM_STA_FLG_FAT_EN_80MHZ);
                assert((s.station_flags&IWM_STA_FLG_MIMO_EN_MSK)==IWM_STA_FLG_MIMO_EN_MIMO2);
                assert((s.station_flags_msk&IWM_STA_FLG_FAT_EN_MSK)==IWM_STA_FLG_FAT_EN_MSK);
            }else assert(!(s.station_flags&IWM_STA_FLG_FAT_EN_MSK));
            assert(h->awdlSharedNative.peerReady(h->awdlNativeDiscovery,s.addr));sta=s.sta_id;
        }else{assert(id==IWM_REMOVE_STA);sta=static_cast<const iwm_rm_sta_cmd*>(wire)->sta_id;assert(sta==5);}
        commands.push_back({id,sta,queue});
        return commands.size()==failAt?failure:Reply::Accepted;
    }
#include "peer-lane-methods.inc"
};
struct ItlIwm {
    Hal h;
    decltype(h.awdlSharedNative) &awdlSharedNative=h.awdlSharedNative;
    ItlP2p::ListenerContextTrace &awdlListenerContextTrace=h.awdlListenerContextTrace;
    decltype(h.awdlNativeDiscovery) &awdlNativeDiscovery=h.awdlNativeDiscovery;
    struct {unsigned sc_generation=7;} com;
    void awdlSharedNativeExpireRxBa(uint64_t);
    std::vector<unsigned> delivered;std::vector<uint32_t> matched;
    bool awdlSharedNativeCurrent(bool){return true;}
    void awdlSharedNativeReceive(const void*,size_t,const ItlAwdl::RawRxMetadata&);
    void awdlSharedNativeOrdered(const void *wire,size_t,const ItlAwdl::RawRxMetadata&,uint32_t matchedBa=0){
        matched.push_back(matchedBa);
        delivered.push_back(static_cast<const uint8_t*>(wire)[80]);
    }
};
struct iwm_rx_mpdu_desc {uint8_t prefix[16];uint32_t reorder_data;};
#include "peer-ba-rx-method.inc"
#include "peer-ba-expiry-method.inc"
static void receivePath(){
    ItlIwm h;auto &lane=h.awdlListenerContextTrace.peerLane;
    auto &n=h.awdlSharedNative;n.ticket.serial=3;n.ticket.mac=n.ticket.phy=1;
    lane.phase=Lane::Ready;lane.serial=3;memcpy(lane.address,n.transferPeer,6);
    auto w=new ItlAwdl::PeerRxBaWindow;lane.rxBa[0]=w;
    w->request.window=64;w->head=10;w->id=3;w->modelEpoch=n.modelEpoch=9;w->installed=true;
    uint8_t raw[48+80]={};raw[0]=80;raw[7]=0x11;raw[12]=3|IWM_RX_MPDU_RES_STATUS_SRC_STA_FOUND;
    raw[15]=5;raw[34]=149;raw[48]=0x88;memcpy(raw+52,n.local,6);memcpy(raw+58,lane.address,6);
    bool old=false;auto rx=[&](unsigned sn,unsigned nssn){
        raw[80]=sn;raw[70]=uint8_t(sn<<4);raw[71]=sn>>4;
        const uint32_t order=(3u<<24)|(sn<<12)|nssn|(old?IWM_RX_MPDU_REORDER_BA_OLD_SN:0u);
        memcpy(raw+16,&order,4);h.awdlSharedNativeReceive(raw,sizeof(raw),ItlAwdl::decodeRawRx(raw,sizeof(raw),true));
    };
    old=true;rx(10,11);assert(h.delivered.empty());old=false;rx(11,10);rx(11,10);assert(h.delivered.empty());
    raw[15]=0;rx(42,43);assert(h.delivered.back()==42 && w->head==10);
    raw[15]=5;old=true;rx(10,12);old=false;assert((h.delivered==std::vector<unsigned>{42,10,11}));
    assert((h.matched==std::vector<uint32_t>{0,9,9}));
    rx(11,12);assert(h.delivered.size()==3);
    raw[3]=IWM_RX_MPDU_MFLG2_AMSDU;raw[4]=0;rx(12,13);assert(h.delivered.size()==3);
    raw[4]=IWM_RX_MPDU_AMSDU_LAST_SUBFRAME;rx(12,13);assert(h.delivered.back()==12);
    // No TX opportunity: expiry still releases after 100 ms, with enough BSD credit.
    auto &model=static_cast<ItlAwdl::SharedNativeDiscovery&>(n);
    model.ticket.generation=7;model.active=true;model.modelHostNs=1;model.endNs=2000000000ULL;
    h.awdlNativeDiscovery.sharedBsd=true;
    raw[3]=0;rx(14,13);assert(w->present);
    h.awdlSharedNativeExpireRxBa(100000999);assert(w->present);
    h.awdlNativeDiscovery.rxCount=h.awdlNativeDiscovery.rxLimit();h.awdlSharedNativeExpireRxBa(101000000);assert(w->present);
    --h.awdlNativeDiscovery.rxCount;h.awdlSharedNativeExpireRxBa(101000000);
    assert(!w->present && h.delivered.back()==14 && h.matched.back()==9 && n.rxTcpTrace.expiryReleased==1);
    rx(16,15);rx(18,15);rx(21,15);assert(w->present);
    h.awdlSharedNativeExpireRxBa(101000000);
    assert(w->present && w->head==17 && h.delivered.back()==16);
    h.awdlSharedNativeExpireRxBa(101000000);
    assert(w->present && w->head==19 && h.delivered.back()==18 && n.rxTcpTrace.expiryReleased==3);
    ++n.modelEpoch;rx(22,23);
    assert(!w->present && h.delivered.back()==22 && h.matched.back()==n.modelEpoch);
    assert(h.delivered[h.delivered.size()-2]==18);
    lane.clearBa();
    // Unmatched packets still take the normal input path. Only a retried aggregate
    // with the local peer station, BSSID, ACK policy and invalid BAID requests repair.
    const uint8_t bssid[]={0,0x25,0,0xff,0x94,0x73};memcpy(raw+64,bssid,6);
    raw[3]=0;raw[5]=0x20;raw[16+3]=127;raw[49]=8;
    auto retry=[&](){h.awdlSharedNativeReceive(raw,sizeof(raw),ItlAwdl::decodeRawRx(raw,sizeof(raw),true));};
    raw[15]=4;retry();raw[15]=5;raw[72]=0x20;retry();raw[72]=0;
    raw[49]=0;retry();raw[49]=8;raw[5]=0;retry();raw[5]=0x20;
    raw[16+3]=3;retry();raw[16+3]=127;++raw[65];retry();--raw[65];
    assert(!lane.missingBaObserved);
    raw[36]=42;retry();retry();assert(!lane.missingBaObserved);
    raw[70]+=16;retry();assert(lane.missingBaObserved==1 && lane.needsSetupNotice(0,1000));
    raw[72]=0x61;retry();assert(lane.missingBaObserved==2 && lane.needsSetupNotice(1,1000));
    raw[5]&=~0x20;raw[72]=2;retry();assert(lane.missingBaObserved==2 && !lane.needsSetupNotice(2,1000));
    raw[72]=0x62;retry();assert(lane.missingBaObserved==3 && lane.needsSetupNotice(2,1000));
    lane.clearBa();assert(!lane.needsSetupNotice(1,1000));
    lane.noteUnboundAggregate(0,4095,301,1010,true,false);
    lane.noteUnboundAggregate(0,0,301,1011,false,false);
    assert(lane.needsSetupNotice(0,1012));
    lane.clearBa();
    lane.noteUnboundAggregate(0,1,302,1013,true,false);
    lane.noteUnboundAggregate(1,2,302,1014,false,false);
    lane.noteUnboundAggregate(1,3,303,1015,false,false);
    assert(!lane.needsSetupNotice(0,1016) && !lane.needsSetupNotice(1,1016));
    lane.clearBa();
}
static void reorder() {
    auto w=new ItlAwdl::PeerRxBaWindow;
    w->request.window=4;w->head=4094;
    std::vector<unsigned> got;
    auto deliver=[&](const uint8_t *p,unsigned n){assert(n==1);got.push_back(*p);};
    auto add=[&](unsigned seq,unsigned nssn,uint8_t v,uint64_t at){
        w->receive(seq,nssn,&v,1,at,deliver);
    };
    add(4095,4094,2,1);add(4095,4094,9,2);add(0,4094,3,3);
    assert(got.empty());add(4094,1,1,4);
    assert((got==std::vector<unsigned>{1,2,3}) && w->head==1 && !w->present);
    add(0,1,9,5);add(3,1,6,6);w->expire(105,100,deliver);assert(got.size()==3);
    w->expire(106,100,deliver);assert(got.back()==6 && w->head==4);
    add(5,4,7,110);add(11,8,10,111);w->advance(12,deliver);
    assert((got==std::vector<unsigned>{1,2,3,6,7,10}) && !w->present);
    add(14,12,11,130);add(15,12,12,131);w->bar(11,deliver);assert(w->present);
    w->bar(14,deliver);assert(!w->present && w->head==16 && got.back()==12);
    w->advance(6,deliver);assert(w->head==16);
    add(17,16,17,150);add(18,16,18,245);add(19,16,19,248);
    w->expire(250,100,deliver,1);
    assert(w->head==16 && got.back()==12);
    const auto before=got.size();add(18,16,99,251);
    assert(w->head==16 && got.size()==before);
    w->expire(251,100,deliver,3);
    assert(got.size()==before+3 && got[before+1]==18 && got.back()==19 && !w->present);
    w->request.window=8;w->head=4093;
    add(1,4093,1,300);add(4095,4093,2,380);
    w->expire(400,100,deliver);assert(w->head==4093 && w->present);
    w->expire(480,100,deliver);assert(w->head==2 && !w->present && got.back()==1);
    delete w;
}
static void earlyReceiveLane(bool quic,bool peerInitiated=false,bool renewal=false){
    Hal h;Probe p{&h,{}};auto &n=h.awdlSharedNative;auto &lane=h.awdlListenerContextTrace.peerLane;
    auto &ticket=h.awdlListenerContextTrace.state.ticket;
    ticket.serial=3;ticket.mac=1;ticket.generation=7;n.ticket=ticket;n.recent=false;
    auto &ring=h.com.txq[18];ring.desc=ring.cmd=h.com.sched_dma.vaddr=&h;ring.cur=ring.tail=255;
    auto &model=static_cast<ItlAwdl::SharedNativeDiscovery&>(n);model.active=model.systemManaged=true;
    uint8_t packet[54+8+1200]={};
    const bool inbound=!quic || peerInitiated;
    memcpy(packet,inbound?n.local:n.otherPublished,6);memcpy(packet+6,inbound?n.otherPublished:n.local,6);
    packet[12]=0x86;packet[13]=0xdd;packet[14]=0x60;
    packet[18]=4;packet[19]=0xb8;packet[20]=quic?17:6;
    packet[54]=0x80;packet[55]=1;packet[56]=0x22;packet[57]=0x42;
    if(quic){packet[58]=4;packet[59]=0xb8;packet[61]=1;packet[62]=0xc0;packet[66]=1;}
    else packet[66]=0x50;
    model.noteTransferPacket(packet,sizeof(packet),inbound,900);
    auto &flow=n.transferFlows[0];
    assert(flow.at==900 && !memcmp(flow.peer,n.otherPublished,6) && !model.transferRecent(1000));
    p.configurePeerLane(1000);assert(p.commands.empty());
    uint8_t offer[33]={0xd0};memcpy(offer+4,n.local,6);memcpy(offer+10,n.transferPeer,6);
    offer[24]=3;offer[26]=9;offer[27]=2;offer[28]=16;
    lane.observeBa(offer,33,n.local,3,true,0);
    p.configurePeerLane(1000);assert(p.commands.empty());
    memcpy(offer+10,n.otherPublished,6);lane.observeBa(offer,33,n.local,3,true,0);
    const uint64_t expired=uint64_t(lane.RequestAgeMs+1)*1000000;
    assert(!p.peerLaneTarget(expired));flow.at=expired;assert(!p.peerLaneTarget(expired));
    flow.at=900;n.published=false;p.configurePeerLane(1000);assert(p.commands.empty());
    n.published=true;++n.ticket.serial;assert(!p.peerLaneTarget(1000));--n.ticket.serial;
    auto &d=h.awdlNativeDiscovery;auto &background=d.peers[0];d.sharedBsd=true;
    background.key.generation=background.key.epoch=1;memcpy(background.key.mac,n.transferPeer,6);
    assert(ItlAwdl::nativePeerIpv6FromMac(background.key.mac,background.key.ip));
    background.published=true;background.synRetried=true;background.synAt=900;
    if(quic){
        assert(!p.peerLaneTarget(1000));
        if(peerInitiated){
            model.noteTransferPacket(packet,sizeof(packet),true,920);
            assert(!p.peerLaneTarget(1000));
        }
        memcpy(packet,inbound?n.otherPublished:n.local,6);memcpy(packet+6,inbound?n.local:n.otherPublished,6);
        packet[54]=0x22;packet[55]=0x42;packet[56]=0x80;packet[57]=2;packet[62]=0x40;
        model.noteTransferPacket(packet,sizeof(packet),!inbound,950);
        assert(!p.peerLaneTarget(1000)); // Wrong return tuple.
        packet[57]=1;model.noteTransferPacket(packet,sizeof(packet),!inbound,950);
        if(peerInitiated){
            // A queued local response alone cannot prove that the peer is still on this connection.
            assert(!p.handshakeReplyAt(n.otherPublished,1000));
            memcpy(packet,n.local,6);memcpy(packet+6,n.otherPublished,6);
            packet[54]=0x80;packet[55]=1;packet[56]=0x22;packet[57]=0x42;
            model.noteTransferPacket(packet,sizeof(packet),true,950);
        }
        assert(p.handshakeReplyAt(n.otherPublished,1000)==950);
    }else{
        flow={}; // SYN-ACK arrived, but the first full-size TLS segment has not.
        auto &owner=d.peers[1];owner.key.generation=owner.key.epoch=1;memcpy(owner.key.mac,n.otherPublished,6);
        assert(ItlAwdl::nativePeerIpv6FromMac(owner.key.mac,owner.key.ip));owner.published=true;
        assert(!p.peerLaneTarget(1000));
        if(renewal){
            owner.lastBaConfirmedNs=400;
            assert(!d.recentBaAgreement(owner.key.mac,399));
            assert(!d.recentBaAgreement(owner.key.mac,400+600000000000ULL));
            owner.retiring=true;assert(!p.peerLaneTarget(1000));owner.retiring=false;
        }else owner.synAckAt=950;
    }
    assert(!memcmp(p.peerLaneTarget(1000),n.otherPublished,6));
    if(quic){
        assert(p.handshakeReplyAt(n.otherPublished,950+6000000000ULL)==950);
        assert(!p.handshakeReplyAt(n.otherPublished,950+model.RetargetIntervalNs));
    }else assert(!p.handshakeReplyAt(n.otherPublished,950+5000000000ULL));
    if(!quic && !renewal){
        auto &incoming=d.peers[1];incoming.incomingSynAt=960;
        n.recent=true;
        assert(!memcmp(p.peerLaneTarget(1000),n.otherPublished,6));
        memcpy(model.transferPeer,n.transferPeer,6);n.transferAtNs=990;
        assert(!memcmp(p.peerLaneTarget(1000),n.transferPeer,6));
        n.transferAtNs=0;n.recent=false;incoming.incomingSynAt=0;
    }
    p.configurePeerLane(1000);
    assert(lane.matches(3,n.otherPublished) && lane.earlyRxSetups==1 && lane.requests[0].pending && !n.recent);
    assert(p.servicePeerBa(1000) && lane.rxBa[0] && lane.baInstalled==1);
    p.configurePeerLane(1000);assert(lane.setups==1);
    if(!quic && !renewal){
        auto &incoming=d.peers[1];incoming.incomingSynAt=960;
        n.recent=true;memcpy(model.transferPeer,n.transferPeer,6);n.transferAtNs=990;
        assert(lane.rxAnswerPending(0,n.modelEpoch));
        assert(p.incomingLaneTarget(1000)==lane.address);
        assert(p.peerLaneTarget(1000)==lane.address);
        incoming.incomingSynAt=0;
        assert(!p.incomingLaneTarget(1000));
        n.transferAtNs=0;n.recent=false;
    }
    if(renewal){
        auto *window=lane.rxBa[0];
        uint8_t wire[64]={};
        window->receive(1,0,wire,sizeof(wire),999,[](const uint8_t*,unsigned){assert(false);});
        assert(window->present);
    }
    if(!quic && !renewal){
        // C252: early ADDBA aged 1971 ms at adoption, then the firmware window expired at 2011 ms.
        constexpr uint64_t ms=1000000;
        const auto deadline=uint64_t(lane.RequestAgeMs)*ms+ItlAwdl::SharedNativeDiscovery::UploadFeedback::CycleNs;
        lane.filter.narrow=true;
        assert(!p.servicePeerBa(2011*ms) && lane.requests[0].pending && lane.rxBa[0]);
        assert(!p.servicePeerBa(deadline) && lane.requests[0].pending);
        // The installed answer gets one cycle even if the open evidence ages out.
        background.synRetried=false;
        auto &receiver=d.peers[1];receiver.synAckAt=0;
        // Recent traffic in the other direction must not hide a new inbound SYN.
        n.recent=true;memcpy(n.transferPeer,lane.address,6);
        receiver.incomingSynAt=2010*ms;receiver.incomingPort=60000;
        assert(!p.servicePeerBa(2011*ms) && lane.requests[0].pending && lane.rxBa[0]);
        receiver.incomingSynAt=0;n.recent=false;memcpy(n.transferPeer,background.key.mac,6);
        assert(p.peerBaAnswerDelay(0,2011*ms,16000)==0);
        assert(!p.servicePeerBa(2011*ms) && lane.requests[0].pending && lane.rxBa[0]);
        assert(p.servicePeerBa(deadline+ms) && !lane.requests[0].pending && !lane.rxBa[0]);
        assert(p.peerBaAnswerDelay(0,deadline+ms,16000)==n.NoVisit);
        background.synRetried=true;
        assert(lane.baEvents[(lane.baEventCount-1)%16].kind==lane.RxRequestExpired);
        lane.filter.narrow=false;
    }
    n.recent=true;p.configurePeerLane(1000);
    if(renewal)assert(h.orderedModels.size()==1 && h.orderedModels.front()==n.modelEpoch);
    assert(lane.removals==1 && lane.matches(3,n.transferPeer) && !lane.rxBa[0] && lane.earlyRxSetups==1);
}
static void competingOpen(Hal &h,uint64_t now){
    auto &d=h.awdlNativeDiscovery;auto &n=h.awdlSharedNative;
    auto &p=d.peers[0];d.sharedBsd=true;p.published=true;
    memcpy(p.key.mac,n.otherPublished,6);p.key.generation=p.key.epoch=1;
    assert(ItlAwdl::nativePeerIpv6FromMac(p.key.mac,p.key.ip));
    uint8_t syn[74]={};memcpy(syn,p.key.mac,6);
    syn[19]=20;syn[20]=6;syn[54]=0xc0;syn[56]=0x22;syn[57]=0x42;syn[66]=0x50;syn[67]=2;
    d.notePeerHandshake(syn,sizeof(syn),false,now-1);
    assert(!d.otherPeerAwaitingSynAck(n.transferPeer,now));
    d.notePeerHandshake(syn,sizeof(syn),false,now);
    assert(d.otherPeerAwaitingSynAck(n.transferPeer,now) && !d.otherPeerAwaitingSynAck(p.key.mac,now));
    assert(!d.otherPeerAwaitingSynAck(n.transferPeer,now+d.TransferFlowLifetimeNs));
    uint8_t reply[74];memcpy(reply,syn,sizeof(reply));memcpy(reply+6,p.key.mac,6);
    reply[54]=0x22;reply[55]=0x42;reply[56]=0xc0;reply[57]=0;reply[67]=0x12;
    d.notePeerHandshake(reply,sizeof(reply),true,now);assert(d.otherPeerAwaitingSynAck(n.transferPeer,now));
    assert(!p.synAckAt);
    uint8_t incoming[74];memcpy(incoming,syn,sizeof(syn));memcpy(incoming+6,p.key.mac,6);
    incoming[57]=0;d.notePeerHandshake(incoming,sizeof(incoming),true,now);
    assert(!d.incomingOpen(p.key.mac,now));
    incoming[57]=0x42;d.notePeerHandshake(incoming,sizeof(incoming),true,now);
    assert(d.incomingOpen(p.key.mac,now)==now && !d.incomingOpen(n.transferPeer,now));
    assert(!d.incomingOpen(p.key.mac,now+5000000000ULL));
    uint8_t tls[75]={};memcpy(tls,incoming,74);tls[19]=21;tls[67]=0x18;
    ++tls[55];d.notePeerHandshake(tls,sizeof(tls),true,now+1);--tls[55];
    assert(p.incomingSynAt==now);
    d.notePeerHandshake(tls,sizeof(tls),true,now+4000000000ULL);
    assert(d.incomingOpen(p.key.mac,now+6817000000ULL)==now+4000000000ULL);
    tls[67]=0x11;d.notePeerHandshake(tls,sizeof(tls),true,now+7000000000ULL);
    assert(!p.incomingSynAt && !p.incomingPort);
    tls[67]=0x18;d.notePeerHandshake(tls,sizeof(tls),true,now+7000000001ULL);
    assert(!p.incomingSynAt);
    reply[65]=1;d.notePeerHandshake(reply,sizeof(reply),true,now);
    assert(p.synAckAt==now);
    d.notePeerHandshake(reply,sizeof(reply),true,now+1);assert(p.synAckAt==now);
    assert(!d.otherPeerAwaitingSynAck(n.transferPeer,now));
    d.notePeerHandshake(syn,sizeof(syn),false,now);d.notePeerHandshake(syn,sizeof(syn),false,now+1);
}
int main(){
    reorder();receivePath();earlyReceiveLane(false);earlyReceiveLane(false,false,true);earlyReceiveLane(true);earlyReceiveLane(true,true);
    for(bool quic : {false,true}){
        Hal h;Probe probe{&h,{}};auto &lane=h.awdlListenerContextTrace.peerLane;
        auto &n=h.awdlSharedNative;auto &ba=lane.txBa;auto &ring=h.com.txq[19];
        lane.phase=Lane::Ready;h.awdlListenerContextTrace.state.ticket.serial=lane.serial=n.ticket.serial=3;n.ticket.mac=1;n.ticket.generation=7;
        memcpy(lane.address,n.transferPeer,6);
        ring.desc=ring.cmd=&h;ring.cur=ring.tail=255;
        auto &flow=n.transferFlows[0];flow.at=900;flow.ports=(49152u<<16)|8770;flow.quic=quic;memcpy(flow.peer,lane.address,6);
        flow.uploadAckBytes=n.BulkTransferBytes;n.transferHt.mcs=255;n.transferHt.generation=7;n.transferHt.observedNs=900;
        n.wide80=lane.wideTxStation=quic;
        n.transferHt.vhtRxMap=0xfffa;n.transferHt.ht=0x0e;
        uint8_t request[33],answer[33];ba.request(request,lane.address,n.local,255,1000);
        assert(lane.controlCurrent(request,33,3) && !lane.controlCurrent(request,33,4));
        memcpy(answer,request,33);memcpy(answer+4,n.local,6);memcpy(answer+10,lane.address,6);
        answer[25]=1;answer[27]=answer[28]=0;answer[29]=2;answer[30]=16;answer[31]=answer[32]=0;
        ++answer[26];lane.observeBa(answer,33,n.local,3);assert(ba.phase==ba.Waiting);
        --answer[26];
        {
            auto retry=ba;uint8_t reoffer[33];const auto cooldown=n.RetargetIntervalNs;
            const uint64_t at=500001000;
            assert(!retry.requestDue(1000,cooldown) && retry.requestDue(at-250000000,cooldown));
            assert(!retry.serviceAtOpening(at-250000001,cooldown));
            assert(retry.serviceAtOpening(at-250000000,cooldown));
            for(auto phase:{retry.Ready,retry.Configuring,retry.Disabling,retry.Closed}){
                auto busy=retry;busy.phase=phase;assert(!busy.serviceAtOpening(at,cooldown));
            }
            retry.request(reoffer,lane.address,n.local,255,at-250000000);
            retry.request(reoffer,lane.address,n.local,255,at);
            assert(reoffer[26]==answer[26] && !retry.requestDue(at+cooldown-1,cooldown));
            auto late=retry;late.observe(answer,33);assert(late.phase==late.Agreed);
            assert(late.serviceAtOpening(at,cooldown));
            assert(!retry.serviceAtOpening(at+cooldown-1,cooldown));
            assert(retry.serviceAtOpening(at+cooldown,cooldown));
            assert(retry.requestDue(at+cooldown,cooldown));
            retry.request(reoffer,lane.address,n.local,255,at+cooldown);
            assert(reoffer[26]!=answer[26] && retry.attempts==1);
            retry.observe(answer,33);assert(retry.phase==retry.Waiting);
            auto refusal=retry;uint8_t denied[33];memcpy(denied,answer,33);
            denied[26]=reoffer[26];denied[27]=37;refusal.observe(denied,33,10000);
            assert(refusal.phase==refusal.Refused && !refusal.requestDue(9999000000ULL,cooldown));
            assert(!refusal.requestDue(29999999999ULL,cooldown) && refusal.requestDue(30000000000ULL,cooldown));
            refusal.request(reoffer,lane.address,n.local,255,30000000000ULL);
            assert(refusal.token!=denied[26] && refusal.attempts==1);
        }
        answer[16]^=1;
        assert(lane.matchesBoundBaAction(answer,33,n.local,3));
        ++answer[26];assert(!lane.matchesBoundBaAction(answer,33,n.local,3));--answer[26];
        ++answer[10];assert(!lane.matchesBoundBaAction(answer,33,n.local,3));--answer[10];
        answer[29]|=4;assert(!lane.matchesBoundBaAction(answer,33,n.local,3));answer[29]&=~4;
        assert(!lane.matchesBoundBaAction(answer,32,n.local,3) && !lane.matchesBoundBaAction(answer,33,n.local,4));
        lane.observeBa(answer,33,n.local,3);assert(ba.phase==ba.Agreed);
        answer[16]^=1;
        probe.rejectQuality=true;ba.window=8;n.transferHt.vhtRxMap=0xfff0;
        assert(probe.servicePeerTxBa(1000) && ba.phase==ba.Closed && !ba.queueEnabled && probe.commands.size()==1);
        ba.window=64;n.transferHt.vhtRxMap=0xfffa;
        probe.rejectQuality=false;ba.phase=ba.Agreed;probe.commands.clear();
        n.pairAtHead=false;
        assert(probe.servicePeerTxBa(1000) && ba.phase==ba.Ready && ba.queueEnabled && lane.txBaAgreements==1);
        assert(ba.wideTableChannel==(quic?149:0));
        {
            auto check=ba;check.window=64;check.next=4070;check.rememberGap(1000,8770);
            auto stalled=[&](unsigned distance,unsigned now=1300,unsigned progress=1001){
                check.next=(4070+distance)&4095;
                return check.gapStalled(now,8770,progress,32000,262);
            };
            assert(!stalled(47) && stalled(60) && stalled(59) && stalled(63) && !stalled(64));
            assert(!stalled(59,1200) && !stalled(59,1300,1250) && !stalled(59,2200));
            assert(!check.gapStalled(1300,8771,1000,32000,262));
            assert(!check.gapStalled(1300,8770,1000,0xffffffff,262));
            uint8_t close[30];ItlAwdl::PeerRxBaWindow::buildDelba(close,lane.address,n.local,0);close[27]=8;
            assert(ItlAwdl::txBaClose(close,30) && !ItlAwdl::rxBaDelba(close,30) && !lane.controlCurrent(close,30,3));
            ba.closingGap=true;assert(lane.controlCurrent(close,30,3) && !lane.controlCurrent(close,30,4));
            close[27]=24;assert(!lane.controlCurrent(close,30,3));ba.closingGap=false;
        }
        assert(probe.commands.size()==3 && probe.commands[0].id==IWM_LQ_CMD && probe.commands[1].id==IWM_SCD_QUEUE_CFG &&
               probe.commands[2].id==IWM_ADD_STA);
        answer[25]=2;answer[26]=0;answer[27]=8;
        lane.observeBa(answer,30,n.local,3);assert(ba.phase==ba.Ready && lane.requests[0].remove);
        lane.requests[0]={};
        auto rx=new ItlAwdl::PeerRxBaWindow{};
        rx->installed=true;rx->id=3;rx->head=4095;rx->present=1;
        lane.rxBa[0]=rx;
        answer[27]=0;answer[28]=39;answer[29]=0;lane.observeBa(answer,30,n.local,3);
        assert(ba.phase==ba.NeedDisable && ba.queueEnabled && lane.baEvents[0].kind==lane.TxDelba && lane.baEvents[0].detail==39);
        ring.cur=0;ring.tail=255;ring.queued=1;ba.next=256;
        assert(!probe.servicePeerTxBa(1000));
        ring.tail=ring.cur=1;ring.queued=0;assert(!probe.servicePeerTxBa(1000));
        ring.tail=ring.cur=0;
        assert(probe.servicePeerTxBa(1000) && ba.phase==ba.Idle && ba.next==256 && !lane.txBaRequests);
        assert(lane.baEvents[1].kind==lane.TxTidDisabled);
        const auto oldToken=ba.token;
        auto &visits=h.awdlListenerContextTrace.residency;
        n.ticket.role=6;visits.ticket=n.ticket;visits.count=1;
        auto &visit=visits.events[0];visit.add[8]=9;visit.add[28]=16;visit.phase=ItlP2p::ListenerTimeEvent::Running;
        visit.uidKnown=visit.starts=1;visit.uid=1;visit.startGp2=80;visit.startNs=1;
        assert(!probe.servicePeerTxBa(1000) && ba.phase==ba.Idle && !lane.txBaRequests);
        n.pairAtHead=true;
        assert(probe.servicePeerTxBa(1000) && ba.phase==ba.Waiting && lane.txBaRequests==1);
        n.pairAtHead=false;
        assert(ba.token!=oldToken && ba.next==256);
        answer[25]=1;answer[27]=answer[28]=0;answer[29]=2;answer[26]=oldToken;
        lane.observeBa(answer,33,n.local,3);assert(ba.phase==ba.Waiting);
        answer[26]=ba.token;lane.observeBa(answer,33,n.local,3);
        assert(probe.servicePeerTxBa(1000) && ba.ready(1000) && lane.txBaAgreements==2 && ba.awaitingRenewedBatch && probe.commands.size()==5 && probe.commands.back().id==IWM_ADD_STA);
        assert(lane.baEvents[2].kind==lane.TxRenewed);
        visit.phase=ItlP2p::ListenerTimeEvent::Ended;
        ba.timeoutTu=1;assert(probe.servicePeerTxBa(1025000) && ba.phase==ba.Idle && lane.baEvents[3].kind==lane.TxTimeout);
        assert(lane.baEvents[4].kind==lane.TxTidDisabled);
        ba.phase=ba.NeedDisable;probe.renewReply=Reply::Unknown;
        assert(probe.servicePeerTxBa(1000) && ba.phase==ba.Closed && lane.txBaRequests==1);
        for(auto failure:{Reply::NotSubmitted,Reply::Unknown,Reply::Accepted}){
            ba.phase=ba.Agreed;probe.renewReply=failure;probe.delbaWhileEnabling=failure==Reply::Accepted;
            assert(probe.servicePeerTxBa(1000) && ba.phase==ba.Closed && !ba.ready(1000));
            assert(lane.txBaAgreements==2 && ba.queueEnabled && lane.baEventCount==5);
        }
        ba.phase=ba.Ready;ba.timeoutTu=0;ba.window=64;n.wide80=true;
        ba.next=196;ba.rememberGap(1000,flow.ports);ba.next=256;
        flow.homeUploadReturnNs=1000;flow.peerTcpAck=0xfffff000;flow.ackedTcpTail=0x8000;
        assert(!probe.servicePeerTxBa(300000000));
        visit.phase=ItlP2p::ListenerTimeEvent::Running;
        ring.queued=1;assert(!probe.servicePeerTxBa(300000000));ring.queued=0;
        assert(probe.servicePeerTxBa(300000000)==!quic);
        if(!quic)assert(ba.phase==ba.NeedDisable && lane.baEvents[5].kind==lane.TxGapClose);
        else assert(ba.phase==ba.Ready);
        visit.phase=ItlP2p::ListenerTimeEvent::Ended;
        assert(lane.rxBa[0]==rx && rx->installed && rx->id==3 && rx->head==4095 && rx->present==1);
        assert(!lane.requests[0].remove && !lane.baRemoved);
        assert(probe.retirePeerLane() && !ba.queueEnabled);
    }
    Lane cache;uint8_t own[]={2,1,1,1,1,1},f[33]={0xd0};
    memcpy(f+4,own,6);f[10]=2;f[15]=10;f[24]=3;f[26]=1;f[27]=2;f[28]=16;
    cache.observeBa(f,33,own,7,true,20);
    f[27]=14;f[26]=5;cache.observeBa(f,33,own,7,true,21);
    f[15]=11;f[26]=30;cache.observeBa(f,33,own,7,true,22);
    cache.serial=7;f[15]=10;memcpy(cache.address,f+10,6);cache.adoptEarly(23);
    assert(cache.baAdopted==2 && cache.requests[0].token==1 && cache.requests[3].token==5);
    f[15]=11;memcpy(cache.address,f+10,6);cache.adoptEarly(3000);assert(cache.baAdopted==2);
    cache.observeBa(f,33,own,7,true,3001);cache.serial=8;cache.adoptEarly(3002);assert(cache.baAdopted==2);

    cache.phase=Lane::Ready;cache.serial=8;f[15]=12;
    cache.observeBa(f,33,own,8,true,3003);
    assert(cache.baForeign==1 && !memcmp(cache.lastBaPeer,f+10,6) && cache.lastBaTid==3);

    (void)&iwm_rx_packet_payload_len;
    for(unsigned scenario=0;scenario<27;++scenario){
        const unsigned mode=scenario>10?0:scenario;
        Hal h;Probe p{&h,{}};auto &t=h.awdlListenerContextTrace.state.ticket;
        t.serial=3;t.mac=1;t.generation=7;h.awdlSharedNative.ticket=t;
        auto &lane=h.awdlListenerContextTrace.peerLane;auto &ring=h.com.txq[18];
        ring.desc=ring.cmd=h.com.sched_dma.vaddr=&h;ring.cur=ring.tail=255;
        h.awdlSharedNative.wide80=mode==0;
        if(mode==1)ring.queued=1;
        if(mode==2)p.failAt=1;
        if(mode==3){p.failAt=2;p.failure=Reply::NotSubmitted;}
        if(mode==4)p.failAt=2;
        p.configurePeerLane(1000);
        if(mode==1){assert(lane.phase==Lane::Empty && p.commands.empty());continue;}
        if(mode==2 || mode==4){assert(lane.phase==Lane::Uncertain && !p.retirePeerLane());continue;}
        if(mode==3){assert(lane.phase==Lane::Empty && p.commands.size()==3);continue;}
        assert(lane.matches(t.serial,h.awdlSharedNative.transferPeer) && p.commands.size()==2);
        uint8_t frame[33]={0xd0},local[6]={2,8,7,6,5,4};memcpy(frame+4,local,6);
        memcpy(frame+10,lane.address,6);frame[24]=3;frame[26]=12;frame[27]=2;frame[28]=16;frame[32]=1;
        lane.observeBa(frame,32,local,t.serial);lane.observeBa(frame,33,local,99);assert(!lane.baRequests);
        lane.observeBa(frame,33,local,t.serial);assert(lane.baRequests==1 && lane.lastBaWindow==64 && lane.lastBaSsn==16);
        p.configurePeerLane(1000);assert(p.commands.size()==2);
        if(scenario==22 || scenario==23){
            p.endDuringAdd=true;
            if(scenario==23){++frame[26];p.requestDuringAdd=frame;}
            assert(p.servicePeerBa(1000) && lane.rxBa[0] && lane.rxBa[0]->request.token==12);
            assert(lane.requests[0].remove && lane.requests[0].pending==(scenario==23));
            lane.filter.narrow=true;
            assert(p.servicePeerBa(1001) && !lane.rxBa[0] && !lane.baAnswers && lane.baRemoved==1);
            lane.filter.narrow=false;
            if(scenario==23)assert(p.servicePeerBa(1002) && lane.rxBa[0]->request.token==13);
            else assert(!p.servicePeerBa(1002) && !lane.rxBa[0]);
            lane.clearBa();continue;
        }
        if(scenario>=19 && scenario<=21){
            // The old ADD_STA can fail after the peer sends a new dialog or retries the same one.
            if(scenario!=21)++frame[26];
            p.requestDuringAdd=frame;
            if(scenario==20)p.baStatus=1;
            else p.baReply=Reply::NotSubmitted;
            assert(p.servicePeerBa(1000) && lane.requests[0].pending && !lane.baInstalled);
            assert(lane.requests[0].token==frame[26] && lane.pendingAtMs[0]==0 && !lane.requests[0].adding);
            p.baReply=Reply::Accepted;p.baStatus=0x8301;
            if(scenario==20)assert(p.servicePeerBa(1000000) && !lane.rxBa[0] && lane.requests[0].pending);
            assert(p.servicePeerBa(1000001) && lane.baInstalled==1 && lane.rxBa[0]->request.token==frame[26]);
            lane.clearBa();continue;
        }
        if(mode>=7){
            if(mode==7)p.baStatus=1;
            if(mode==8)h.com.sc_rxba_data[3].baid=3;
            if(mode==9)p.baReply=Reply::NotSubmitted;
            if(mode==10)p.baReply=Reply::Unknown;
            assert(p.servicePeerBa(1000) && !lane.baInstalled && !lane.baAcked && lane.baErrors);
            assert((lane.disabledSerial==t.serial)==(mode==10));
            if(mode<=8){assert(p.servicePeerBa(1000) && lane.baRemoved==1);}
            assert(!lane.rxBa[0]);continue;
        }
        if(mode==0){
            assert(p.servicePeerBa(1000) && lane.baInstalled==1 && lane.rxBa[0]->id==3);
            assert(lane.rxWork() && lane.rxMoveBusy());

            auto foreign=frame[15];++frame[15];frame[26]=73;
            lane.observeBa(frame,33,local,t.serial,true);
            assert(lane.baForeign==1 && lane.requests[0].token==12);
            frame[15]=foreign;frame[26]=12;
            auto &trace=h.awdlListenerContextTrace;trace.action=14;t.role=6;h.awdlSharedNative.ticket.role=6;
            trace.count=1;auto &record=trace.commands[0];record.finishedNs=1;
            record.generationBefore=record.generationAfter=t.generation;
            record.dmaBefore=record.dmaAfter=t.dmaEpoch;record.command=IWM_MAC_CONTEXT_CMD;
            record.proof=unsigned(ItlP2p::Completion::FirmwareAck);record.length=sizeof(iwm_mac_ctx_cmd);
            auto c=reinterpret_cast<iwm_mac_ctx_cmd*>(record.payload);c->id_and_color=t.mac;c->tsf_id=t.tsf;
            c->mac_type=6;c->action=1;c->filter_flags=ItlP2p::listenerRxFilter(6,14);
            memcpy(c->node_addr,h.awdlSharedNative.local,6);
            ring.queued=1;
            assert(!p.servicePeerBa(1000) && !lane.filter.narrow && !lane.disabledSerial);
            ring.queued=0;
            assert(p.servicePeerBa(1000) && lane.filter.narrow);
            auto &events=h.awdlListenerContextTrace.residency;
            events.ticket=t;events.ticket.role=6;events.count=1;
            auto &e=events.events[0];e.add[8]=9;e.add[28]=16;e.phase=ItlP2p::ListenerTimeEvent::Running;
            e.uidKnown=e.starts=1;e.uid=1;e.startGp2=80;e.startNs=1;
            h.awdlSharedNative.ticket.role=6;
            if(scenario==25){
                auto &native=h.awdlSharedNative;auto &discovery=h.awdlNativeDiscovery;
                auto &competitor=discovery.peers[0];
                memcpy(competitor.key.mac,native.otherPublished,6);
                competitor.published=true;competitor.synRetried=true;competitor.synAt=1000;
                memcpy(native.transferPeer,lane.address,6);native.recent=true;
                assert(p.servicePeerBa(1001) && lane.filter.narrow && lane.baAcked==1);
                e.phase=ItlP2p::ListenerTimeEvent::Ended;e.ends=1;
                assert(p.servicePeerBa(1002) && !lane.filter.narrow && lane.rxBa[0]->offered);
                lane.clearBa();continue;
            }
            assert(p.servicePeerBa(1000) && lane.baAcked==1);
            assert(lane.rxWork() && !lane.rxMoveBusy());
            lane.rxBa[0]->present=1;assert(lane.rxMoveBusy());lane.rxBa[0]->present=0;
            lane.requests[1].pending=true;assert(lane.rxMoveBusy());lane.requests[1].pending=false;
            if(scenario==26){
                auto &n=h.awdlSharedNative;auto &d=h.awdlNativeDiscovery;n.recent=false;
                constexpr uint64_t cycle=ItlAwdl::SharedNativeDiscovery::UploadFeedback::CycleNs;
                competingOpen(h,10000);d.peers[0].synRetried=false;d.peers[0].synAckAt=10000;d.peers[0].incomingSynAt=0;
                d.peers[1].published=true;memcpy(d.peers[1].key.mac,lane.address,6);
                d.peers[1].synAckAt=5000;
                d.peers[1].key.epoch=d.peers[1].key.generation=1;
                assert(ItlAwdl::nativePeerIpv6FromMac(lane.address,d.peers[1].key.ip));
                memcpy(frame+10,n.otherPublished,6);lane.observeBa(frame,33,local,t.serial,true,1);
                lane.rxBa[0]->lastActivityNs=10000;
                assert(!p.servicePeerBa(cycle+9999) && !lane.idleDelbaAcked);
                lane.rxBa[0]->present=1;assert(!p.servicePeerBa(cycle+10000));
                lane.rxBa[0]->present=0;
                assert(p.handshakeReplyAt(lane.address,cycle+10001)==5000);assert(p.earlyLaneTarget(cycle+10001));assert(p.idleTransferOwner(cycle+10001));assert(p.handshakeReplyAt(n.otherPublished,cycle+10001)==10000);
                assert(p.servicePeerBa(cycle+10001) && lane.idleDelbaAcked==1);
                lane.clearBa();continue;
            }
            if(scenario==0){
                // A different peer retries a SYN while this peer still owns the active BA.
                auto &foreignPeer=h.awdlNativeDiscovery.peers[1];
                foreignPeer.key.mac[0]=2;foreignPeer.key.mac[5]=42;
                foreignPeer.published=true;foreignPeer.synRetried=true;foreignPeer.synAt=1001;
                auto &native=h.awdlSharedNative;
                memcpy(native.transferPeer,lane.address,6);native.recent=true;
                e.phase=ItlP2p::ListenerTimeEvent::Ended;e.ends=1;
                const auto *installed=lane.rxBa[0];
                auto &rx=native.transferFlows[native.transferFlowIndex];
                memcpy(rx.peer,lane.address,6);rx.tcpInbound=true;rx.lastBulkRxNs=1000;
                assert(!p.servicePeerBa(1001) && lane.filter.narrow && lane.rxBa[0]==installed);
                rx={};
                assert(p.servicePeerBa(1001) && !lane.filter.narrow && lane.rxBa[0]==installed);
                foreignPeer.synRetried=false;
                assert(p.servicePeerBa(1002) && lane.filter.narrow && lane.rxBa[0]==installed);
                // A real QUIC Initial offer gets the same bounded filter opening.
                auto &model=static_cast<ItlAwdl::SharedNativeDiscovery&>(native);
                model.active=model.systemManaged=true;model.ticket.generation=t.generation;
                model.modelEpoch=1;
                foreignPeer.key.generation=model.ticket.generation;foreignPeer.key.epoch=model.modelEpoch;
                foreignPeer.prepared=true;
                memcpy(foreignPeer.key.mac,native.otherPublished,6);
                assert(ItlAwdl::nativePeerIpv6FromMac(foreignPeer.key.mac,foreignPeer.key.ip));
                uint8_t quic[1262]={};
                memcpy(quic,foreignPeer.key.mac,6);memcpy(quic+6,native.local,6);
                quic[12]=0x86;quic[13]=0xdd;quic[14]=0x60;quic[20]=17;
                assert(ItlAwdl::nativePeerIpv6FromMac(quic+6,quic+22));
                memcpy(quic+38,foreignPeer.key.ip,16);
                quic[18]=quic[58]=4;quic[19]=quic[59]=0xb8;
                quic[54]=0xc0;quic[56]=0xc1;quic[61]=1;quic[62]=0xc0;quic[66]=1;
                const auto cycle=ItlAwdl::SharedNativeDiscovery::UploadFeedback::CycleNs;
                const auto offer=3*cycle;
                model.noteTransferPacket(quic,sizeof(quic),false,offer);
                assert(model.otherPeerQuicOpening(h.awdlNativeDiscovery,lane.address,offer)==model.transferFlows[0].peer);
                auto *window=lane.rxBa[0];
                const auto oldActivity=window->lastActivityNs;
                window->lastActivityNs=offer-1;
                assert(!p.servicePeerBa(offer) && lane.filter.narrow);
                window->lastActivityNs=oldActivity;window->present=1;
                assert(!p.servicePeerBa(offer) && lane.filter.narrow);
                window->present=0;
                assert(p.servicePeerBa(offer) && !lane.filter.narrow && lane.rxBa[0]==installed);
                assert(!p.servicePeerBa(offer+cycle-1) && !lane.filter.narrow);
                assert(p.servicePeerBa(offer+cycle) && lane.filter.narrow && lane.rxBa[0]==installed);
                for(auto &flow:model.transferFlows)flow.reset();
                foreignPeer.published=false;native.recent=false;
                e.phase=ItlP2p::ListenerTimeEvent::Running;e.ends=0;
            }
            if(scenario==18){
                lane.noteMissingBa(0,2000);assert(!lane.missingBaObserved);
                lane.noteMissingBa(1,2000);
                assert(!lane.needsSetupNotice(1,2000+uint64_t(lane.RequestAgeMs)*1000000));
                assert(p.servicePeerBa(2000) && lane.setupRequiredSent==1 && lane.setupRequiredAcked==1);
                lane.noteMissingBa(1,2001);
                assert(!p.servicePeerBa(2001));
                uint8_t notice[30];
                ItlAwdl::PeerRxBaWindow::buildDelba(notice,lane.address,local,1,ItlAwdl::SetupRequired);
                assert(!lane.controlCurrent(notice,sizeof(notice),t.serial));
                lane.setupRequiredTid=1;assert(lane.controlCurrent(notice,sizeof(notice),t.serial));
                frame[27]=6;lane.observeBa(frame,33,local,t.serial,true,1);
                assert(!lane.controlCurrent(notice,sizeof(notice),t.serial));
                e.phase=ItlP2p::ListenerTimeEvent::Ended;
                p.baStatus=0x8401;assert(p.servicePeerBa(2002) && lane.rxBa[1] && lane.rxBa[1]->installed && !lane.expiredBa);
                lane.clearBa();continue;
            }
            if(scenario==24){
                auto &n=h.awdlSharedNative;auto &d=h.awdlNativeDiscovery;n.recent=false;
                competingOpen(h,900);d.peers[0].lastBaConfirmedNs=800;
                memcpy(n.transferPeer,n.otherPublished,6);memcpy(n.otherPublished,lane.address,6);n.transferAtNs=500;
                memcpy(frame+10,n.transferPeer,6);lane.observeBa(frame,33,local,t.serial,true,0);
                // Even without a competing SYN retry the returning peer can request an orderly handoff.
                d.peers[0].synRetried=false;
                assert(!p.earlyLaneTarget(uint64_t(lane.RequestAgeMs+1)*1000000));
                lane.rxBa[0]->present=1;assert(!p.servicePeerBa(1000));lane.rxBa[0]->present=0;
                assert(p.servicePeerBa(1000) && lane.idleDelbaAcked==1);
                e.phase=ItlP2p::ListenerTimeEvent::Ended;
                assert(p.servicePeerBa(1000) && !lane.rxBa[0]);
                assert(p.servicePeerBa(1000) && !lane.filter.narrow);
                p.configurePeerLane(1000);
                assert(lane.matches(t.serial,n.transferPeer) && lane.requests[0].pending && lane.baAdopted==1);
                lane.clearBa();continue;
            }
            if(scenario==17){
                competingOpen(h,2000);
                assert(!p.servicePeerBa(2001) && !lane.rxBa[0]->closeStartedNs);
                h.awdlSharedNative.recent=false;
                auto &in=h.awdlSharedNative.transferFlows[0];in.tcpInbound=true;in.ports=(49152u<<16)|8770;in.at=1900;
                memcpy(in.peer,lane.address,6);
                assert(!p.servicePeerBa(2001) && !lane.rxBa[0]->closeStartedNs);
                const auto count=lane.baEventCount;assert(count && count<=16);
                assert(lane.baEvents[count-1].kind==lane.KeepHandshake &&
                       !memcmp(lane.baEvents[count-1].owner,lane.address,6) &&
                       !memcmp(lane.baEvents[count-1].other,h.awdlSharedNative.otherPublished,6));
                assert(!p.servicePeerBa(2001) && lane.baEventCount==count);
                in.ports=(8770u<<16)|49152; // Reply to an outbound discovery is not an incoming upload.
                auto &owner=h.awdlNativeDiscovery.peers[1];
                memcpy(owner.key.mac,lane.address,6);owner.key.generation=owner.key.epoch=1;
                assert(ItlAwdl::nativePeerIpv6FromMac(owner.key.mac,owner.key.ip));owner.published=true;
                owner.lastBaConfirmedNs=1900;h.awdlSharedNative.transferAtNs=1200;
                assert(!p.servicePeerBa(2001) && !lane.rxBa[0]->closeStartedNs);
                h.awdlSharedNative.transferAtNs=0;owner.lastBaConfirmedNs=0;
                assert(p.servicePeerBa(2001) && lane.idleDelbaAcked==1);
                e.phase=ItlP2p::ListenerTimeEvent::Ended;
                assert(p.servicePeerBa(2002) && !lane.rxBa[0]);
                assert(p.servicePeerBa(2003) && !lane.filter.narrow);
                continue;
            }
            if(scenario>10){
                auto &n=h.awdlSharedNative;auto window=lane.rxBa[0];
                n.recent=false;
                const auto activeAt=window->lastActivityNs;
                e.phase=ItlP2p::ListenerTimeEvent::Ended;
                p.configurePeerLane(activeAt+500000000);
                assert(lane.rxBa[0]==window && lane.setups==1 && !lane.removals);
                assert(!p.servicePeerBa(activeAt+500000000) && !window->closeStartedNs);
                const auto idle=activeAt+n.RetargetIntervalNs;
                if(scenario==13){
                    auto &d=h.awdlNativeDiscovery;auto &owner=d.peers[1];
                    memcpy(owner.key.mac,lane.address,6);owner.key.generation=owner.key.epoch=1;
                    assert(ItlAwdl::nativePeerIpv6FromMac(owner.key.mac,owner.key.ip));owner.published=true;
                    owner.incomingSynAt=idle-1;
                    assert(!p.servicePeerBa(idle) && !window->closeStartedNs);
                    owner.incomingSynAt=idle-5000000000ULL;
                }
                if(scenario==15 || scenario==16){
                    if(scenario==15)n.published=false;
                    else{++n.transferPeer[5];n.recent=true;}
                    p.configurePeerLane(idle);
                    assert(lane.removals==1 && !lane.rxBa[0] && !lane.filter.saved);
                    assert(scenario==15?(lane.phase==Lane::Empty && lane.lastRetireReasons==4):
                        (lane.matches(t.serial,n.transferPeer) && lane.lastRetireReasons==8));
                    continue;
                }
                if(scenario==11){
                    n.recent=true;p.configurePeerLane(idle);
                    assert(!p.servicePeerBa(idle) && !window->closeStartedNs);
                    n.recent=false;window->lastActivityNs=idle;
                    assert(!p.servicePeerBa(idle+1));
                    frame[25]=2;frame[27]=8;lane.observeBa(frame,30,local,t.serial);
                    assert(p.servicePeerBa(idle+2) && !lane.rxBa[0]);
                }else if(scenario==12){
                    e.phase=ItlP2p::ListenerTimeEvent::Ended;
                    assert(!p.servicePeerBa(idle) && window->closeStartedNs==idle);
                    assert(p.servicePeerBa(idle+3000000000ULL) && lane.idleDelbaForced==1);
                }else{
                    e.phase=ItlP2p::ListenerTimeEvent::Running;
                    p.ackDelba=scenario==13;
                    assert(p.servicePeerBa(idle) && window->closeTries==1);
                    uint8_t close[30];window->buildDelba(close,lane.address,n.local,0);
                    assert(ItlAwdl::baControl(close,sizeof(close)));
                    close[27]=8;assert(ItlAwdl::txBaClose(close,sizeof(close)) && !lane.controlCurrent(close,sizeof(close),t.serial));
                    if(scenario==14){
                        assert(!p.servicePeerBa(idle+1) && window->closeTries==1);
                        assert(p.servicePeerBa(idle+300000000) && p.servicePeerBa(idle+600000000));
                    }
                    e.phase=ItlP2p::ListenerTimeEvent::Ended;
                    assert(p.servicePeerBa(idle+700000000) && !lane.rxBa[0]);
                    assert(lane.idleDelbaAcked==unsigned(scenario==13) && lane.idleDelbaForced==unsigned(scenario==14));
                }
                e.phase=ItlP2p::ListenerTimeEvent::Ended;
                p.configurePeerLane(idle+4000000000ULL);
                assert(lane.phase==Lane::Empty && !lane.filter.saved);
                continue;
            }
            e.phase=ItlP2p::ListenerTimeEvent::Ended;
            frame[25]=2;frame[27]=8;lane.observeBa(frame,30,local,t.serial);
            assert(p.servicePeerBa(1000) && !lane.rxBa[0] && lane.baRemoved==1);
            assert(p.servicePeerBa(1000) && !lane.filter.narrow && !lane.filter.saved && lane.filter.changes==(scenario==0?6u:2u));
        }
        if(mode==5){++h.awdlSharedNative.transferPeer[5];p.configurePeerLane(1000);assert(p.commands.size()==6 && lane.setups==2);}
        if(mode==6){p.failAt=4;assert(!p.retirePeerLane() && lane.phase==Lane::Uncertain);continue;}
        h.awdlSharedNative.recent=false;p.configurePeerLane(1000);
        assert(lane.phase==Lane::Empty && p.commands.back().id==IWM_REMOVE_STA);
    }
    printf("PASS peer queue setup, peer replacement, scoped ADDBA, firmware BAID, peer/TID isolation, wrap, duplicate, timeout, DELBA and teardown; lane=%zu trace=%zu\n",sizeof(Lane),sizeof(ItlP2p::ListenerContextTrace));
}
