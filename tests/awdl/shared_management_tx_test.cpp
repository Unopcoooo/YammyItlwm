#include <cassert>
#include <cstring>
#include <cstdio>
#include <vector>
#include "coexistence-native-abi.hpp"
#include "SharedManagementTx.hpp"
#include "ListenerContextTrace.hpp"
static std::vector<uint8_t> reply(unsigned slot){
    std::vector<uint8_t> v(sizeof(iwm_rx_packet)+sizeof(iwm_tx_resp)+sizeof(iwm_agg_tx_status)+4);
    auto p=reinterpret_cast<iwm_rx_packet*>(v.data());p->len_n_flags=htole32(uint32_t(v.size()-4));
    p->hdr.code=IWM_TX_CMD;p->hdr.qid=2;p->hdr.idx=uint8_t(slot);
    auto tx=reinterpret_cast<iwm_tx_resp*>(p->data);tx->frame_count=1;tx->byte_cnt=htole16(40);
    tx->frame_ctrl=htole16(0xd0);tx->status[0].status=htole16(1);
    p->data[sizeof(iwm_tx_resp)+sizeof(iwm_agg_tx_status)]=uint8_t(slot+1);return v;
}
int main(){
    using ItlP2p::SharedManagementTx;
    // A directed MI uses queue 2, non-QoS management and 6 Mbit/s.
    // Hardware may report the on-air Retry bit. Only a matching SUCCESS is an ACK.
    for(unsigned status : {1u,2u,0x83u})for(unsigned raTid : {0x28u,0x58u,0x20u,0u}){
        using Ack=SharedManagementTx::AckResult;
        SharedManagementTx m;auto wire=reply(4);
        auto p=reinterpret_cast<iwm_rx_packet*>(wire.data());
        auto tx=reinterpret_cast<iwm_tx_resp*>(p->data);
        tx->ra_tid=uint8_t(raTid);tx->frame_ctrl=htole16(0x08d0);tx->byte_cnt=htole16(138);
        tx->initial_rate=htole32((1u<<14)|13);tx->status[0].status=htole16(status);
        assert(m.begin(5,6,17,4,100,138,0xd0));
        assert(!m.responseMatches(p,5,6,17));
        m.requestedRate=13;assert(m.responseMatches(p,5,6,17));
        m.completed(p,200);
        assert(m.reclaimed==1 && !m.owner.pending);
        const Ack success=raTid==0x28?Ack::Acked:Ack::None;
        assert(m.ackResult(5,6,17)==(status==1?success:status==2?Ack::DirectDone:Ack::Missing));
        assert(m.ackResult(5,6,18)==Ack::None);
    }
    for(auto reason:{SharedManagementTx::PeerLaneChanged,SharedManagementTx::AggregateRateChanged}){
        SharedManagementTx frame;
        assert(!frame.dataLaneChangedBeforeSubmit());
        frame.error=reason;assert(frame.dataLaneChangedBeforeSubmit());
        frame.owner.pending=true;assert(!frame.dataLaneChangedBeforeSubmit());
        frame.owner.pending=false;frame.submittedNs=1;assert(!frame.dataLaneChangedBeforeSubmit());
        frame.submittedNs=0;frame.owner.attempted=true;assert(!frame.dataLaneChangedBeforeSubmit());
    }
    {
        SharedManagementTx a,b;
        assert(a.begin(5,6,11,255,100,1100,8,19) && b.begin(5,6,11,0,100,1100,8,19));
        a.qosSequence=4095;b.qosSequence=0;a.requestedRate=b.requestedRate=0x104;
        uint8_t raw[sizeof(iwm_rx_packet)+sizeof(iwm_ba_notif)]={};
        auto p=reinterpret_cast<iwm_rx_packet*>(raw);p->hdr.code=IWM_BA_NOTIF;p->len_n_flags=htole32(sizeof(raw)-4);
        auto &ba=*reinterpret_cast<iwm_ba_notif*>(p->data);ba.scd_flow=19;ba.sta_id=5;ba.tid=1;
        ba.seq_ctl=htole16(4095<<4);ba.scd_ssn=0;ba.txed=2;ba.txed_2_done=1;ba.bitmap=2;
        assert(!b.baProgress(p,4095,2) && !b.baAcknowledged);
        ba.tid=0;ba.scd_ssn=3;assert(!a.baProgress(p,4095,2) && !a.baRetired);
        ba.scd_ssn=0;assert(!b.baProgress(p,4095,2) && b.baAcknowledged && !b.baRetired);
        assert(a.baProgress(p,4095,2) && !a.baAcknowledged && !a.baProgress(p,4095,2));
        ba.bitmap=0;ba.scd_ssn=1;assert(b.baProgress(p,4095,2) && b.baAcknowledged);
        a.completeBa(200);b.completeBa(201);
        assert(a.ackResult(5,6,11)==SharedManagementTx::AckResult::Missing);
        assert(b.ackResult(5,6,11)==SharedManagementTx::AckResult::Acked);
        assert(b.ackResult(5,7,11)==SharedManagementTx::AckResult::None);
    }
    {
        // C125k queue 2 slot 182, returned 1.5 us before the TX window ended.
        uint8_t wire[]={48,0,0,32,28,0,182,2,1,1,0,0,5,128,0,0,
          104,8,0,0,0,0,0,0,0,0,0,0,0,0,0,0,182,32,48,128,48,153,
          4,6,128,32,8,8,1,2,0,0,183,11,0,0};
        auto p=reinterpret_cast<iwm_rx_packet*>(wire);
        auto tx=reinterpret_cast<iwm_tx_resp*>(p->data);
        SharedManagementTx m;
        assert(m.begin(5,6,11,182,100,1540,8));
        assert(!m.responseMatches(p,5,6,11));
        m.requestedRate=5;
        assert(m.responseMatches(p,5,6,11));
        assert(!m.responseMatches(p,5,7,11));
        tx->frame_ctrl=htole16(0x0c08);
        assert(!m.responseMatches(p,5,6,11));
        tx->frame_ctrl=htole16(0x0808);
        p->hdr.idx=181;
        assert(!m.responseMatches(p,5,6,11));
        p->hdr.idx=182;
        m.completed(p,200);
        assert(m.ackResult(5,6,11)==SharedManagementTx::AckResult::Acked);
    }
    {
        using Ack=SharedManagementTx::AckResult;
        const unsigned statuses[]={0x201,0x83,2,0x8d,0x8e};
        const Ack results[]={Ack::Acked,Ack::Missing,Ack::DirectDone,Ack::UnsupportedTid,Ack::None};
        for(unsigned i=0;i<sizeof(statuses)/sizeof(statuses[0]);++i){
            SharedManagementTx m;auto wire=reply(4);
            auto p=reinterpret_cast<iwm_rx_packet*>(wire.data());
            auto tx=reinterpret_cast<iwm_tx_resp*>(p->data);
            tx->byte_cnt=htole16(1100);tx->frame_ctrl=htole16(8);
            tx->status[0].status=htole16(statuses[i]);tx->initial_rate=htole32((1u<<14)|5);
            assert(m.begin(5,6,17,4,100,1100,8));m.requestedRate=5;
            assert(m.ackResult(5,6,17)==Ack::None && m.responseMatches(p,5,6,17));
            m.completed(p,200);
            assert(m.ackResult(5,6,17)==results[i] && m.ackResult(5,7,17)==Ack::None);
            m.requestedRate=0;
            assert(m.ackResult(5,6,17)==Ack::None);
        }
    }
    {
        using Ack=SharedManagementTx::AckResult;
        // Single-frame firmware success may have a different PHY rate than requested.
        for(unsigned reported : {0x100u,0x107u,5u,0x108u,0x901u,0x2101u}){
            SharedManagementTx m;
            auto wire=reply(4);
            auto p=reinterpret_cast<iwm_rx_packet*>(wire.data());
            auto tx=reinterpret_cast<iwm_tx_resp*>(p->data);
            tx->byte_cnt=htole16(1100);tx->frame_ctrl=htole16(8);
            tx->initial_rate=htole32((1u<<14)|reported);
            assert(m.begin(5,6,17,4,100,1100,8));m.requestedRate=0x104;
            assert(m.responseMatches(p,5,6,17));
            m.completed(p,200);
            assert(m.ackResult(5,6,17)==Ack::Acked && m.ackResult(5,7,17)==Ack::None);
            const auto saved=reinterpret_cast<const iwm_rx_packet*>(m.response);
            const auto flags=reinterpret_cast<const iwm_tx_resp*>(saved->data)->initial_rate;
            const auto actual=ItlAwdl::listenerPhyRate(le32toh(flags));
            assert(actual==reported);
            assert(ItlAwdl::listenerSisoHt(actual)==(reported==0x100 || reported==0x107));
        }
    }
    {
        using namespace ItlP2p;
        ListenerContextTrace trace;
        SharedMacResources::Ticket ticket;
        ticket.mac=1;ticket.generation=5;ticket.dmaEpoch=6;ticket.role=6;ticket.tsf=1;
        trace.state.ticket=ticket;
        auto recordMac=[&](unsigned action,bool twoGhz){
            auto &r=trace.commands[trace.count++];
            r.command=IWM_MAC_CONTEXT_CMD;r.length=sizeof(iwm_mac_ctx_cmd);
            r.generationBefore=r.generationAfter=ticket.generation;
            r.dmaBefore=r.dmaAfter=ticket.dmaEpoch;
            r.proof=uint32_t(Completion::FirmwareAck);r.finishedNs=1;
            iwm_mac_ctx_cmd cmd={};
            cmd.id_and_color=htole32(ticket.mac);cmd.action=htole32(action);
            cmd.mac_type=htole32(ticket.role);cmd.tsf_id=htole32(ticket.tsf);
            listenerTxProfile(cmd,twoGhz);
            memcpy(r.payload,&cmd,sizeof(cmd));
        };
        recordMac(1,true);
        assert(listenerTxProfileMatches(*trace.currentMacImage(ticket),true));
        recordMac(2,false);
        trace.active=1;
        assert(!trace.currentMacImage(ticket));
        trace.active=Invalid;
        assert(listenerTxProfileMatches(*trace.currentMacImage(ticket),false));
        assert(!listenerTxProfileMatches(*trace.currentMacImage(ticket),true));
        trace.commands[1].proof=uint32_t(Completion::Ambiguous);
        assert(!trace.currentMacImage(ticket));
        trace.commands[1].proof=uint32_t(Completion::FirmwareAck);
        recordMac(3,false);
        assert(!trace.currentMacImage(ticket));
        trace.count=1;
        for(unsigned i=0;i<4*ListenerCommandCapacity;++i){
            const auto slot=trace.appendCommand();
            assert(slot<ListenerCommandCapacity && trace.appendCommand()==Invalid);
            trace.commands[slot].command=IWM_PHY_CONTEXT_CMD;
            trace.commands[slot].finishedNs=i+1;
            trace.active=Invalid;
            assert(listenerTxProfileMatches(*trace.currentMacImage(ticket),true));
        }
        assert(trace.count==ListenerCommandCapacity && trace.lastMacRecord(ticket)==0);
        assert(trace.commands[1].finishedNs==3*ListenerCommandCapacity+2);
    }
    for(unsigned i=0;i<1025;++i){
        SharedManagementTx m;unsigned slot=i%256;assert(m.begin(5,6,i+1,slot,100));
        assert(!m.begin(5,6,i+2,slot,100));auto wire=reply(slot);
        auto p=reinterpret_cast<const iwm_rx_packet*>(wire.data());
        assert(m.responseMatches(p,5,6,i+1));assert(!m.responseMatches(p,6,6,i+1));
        assert(!m.responseMatches(p,5,7,i+1));assert(!m.responseMatches(p,5,6,i+2));
        const size_t offsets[]={offsetof(iwm_rx_packet,len_n_flags),offsetof(iwm_rx_packet,hdr)+offsetof(iwm_cmd_header,code),
            offsetof(iwm_rx_packet,hdr)+offsetof(iwm_cmd_header,flags),offsetof(iwm_rx_packet,hdr)+offsetof(iwm_cmd_header,idx),
            offsetof(iwm_rx_packet,hdr)+offsetof(iwm_cmd_header,qid),sizeof(iwm_rx_packet)+offsetof(iwm_tx_resp,frame_count),
            sizeof(iwm_rx_packet)+offsetof(iwm_tx_resp,byte_cnt),sizeof(iwm_rx_packet)+offsetof(iwm_tx_resp,frame_ctrl),wire.size()-4};
        for(auto at:offsets){auto bad=wire;bad[at]^=1;assert(!m.responseMatches(reinterpret_cast<const iwm_rx_packet*>(bad.data()),5,6,i+1));}
        m.owner.quarantine();assert(m.owner.pending && m.responseMatches(p,5,6,i+1));
        m.completed(p,200);assert(!m.owner.pending && m.reclaimed==1 && m.status==1);
        assert(!m.responseMatches(p,5,6,i+1));assert(m.responseBytes==wire.size());assert(!memcmp(m.response,wire.data(),wire.size()));
    }
    SharedManagementTx bad;assert(!bad.begin(5,6,1,256,100));assert(!bad.begin(0,6,1,0,100));
    SharedManagementTx cancel;assert(cancel.begin(5,6,1,0,100));cancel.owner.quarantine();assert(cancel.owner.pending);
    cancel.owner.deviceQuiesced();assert(!cancel.owner.pending);
    SharedManagementTx observed;assert(observed.begin(5,6,17,0,100));
    auto good=reply(0);auto packet=reinterpret_cast<iwm_rx_packet*>(good.data());
    observed.observeResponse(packet,5,6,17,110);
    assert(observed.rxSeen==1 && observed.laneSeen==1 && !observed.laneRejected);
    assert(observed.owner.pending && !observed.reclaimed && !observed.replies);
    assert(observed.firstLaneBytes==good.size() && !memcmp(observed.firstLane,good.data(),good.size()));
    packet->hdr.qid=3;observed.observeResponse(packet,5,6,17,120);
    assert(observed.rxSeen==2 && observed.laneSeen==1 && observed.lastRxQueue==3);
    packet->hdr.qid=0x82;observed.observeResponse(packet,5,6,17,130);
    assert(observed.laneSeen==2 && observed.laneRejected==1 && observed.lastLane[7]==0x82);
    packet->hdr.qid=2;observed.owner.quarantine();observed.observeResponse(packet,6,7,18,140);
    assert(observed.laneRejected==2 && observed.lastLaneGeneration==6 && observed.lastLaneDma==7);
    std::vector<uint8_t> oversized(256,0xab);auto large=reinterpret_cast<iwm_rx_packet*>(oversized.data());
    large->len_n_flags=htole32(252);large->hdr.qid=2;
    observed.observeResponse(large,5,6,17,150);
    assert(observed.lastLaneBytes==256 && !memcmp(observed.lastLane,oversized.data(),64));
    assert(observed.firstLaneBytes==good.size() && observed.firstLane[7]==2);
    assert(observed.owner.pending && !observed.reclaimed && !observed.completedNs);
    packet->hdr.qid=2;assert(observed.responseMatches(packet,5,6,17));observed.completed(packet,160);
    const auto count=observed.rxSeen;observed.observeResponse(packet,5,6,17,170);
    assert(observed.rxSeen==count && !observed.owner.pending && observed.reclaimed==1);
    for(unsigned bytes:{30u,33u}){
        SharedManagementTx ba;auto wire=reply(4);auto pkt=reinterpret_cast<iwm_rx_packet*>(wire.data());
        assert(!ba.begin(5,6,17,4,100,bytes,0xd0,2));
        assert(ba.begin(5,6,17,4,100,bytes,0xd0,18));
        auto tx=reinterpret_cast<iwm_tx_resp*>(pkt->data);
        pkt->hdr.qid=18;tx->ra_tid=0x58;tx->byte_cnt=htole16(bytes);tx->frame_ctrl=htole16(0x08d0);
        assert(ba.responseMatches(pkt,5,6,17));
        tx->ra_tid=0x50;assert(!ba.responseMatches(pkt,5,6,17));
    }
    for(unsigned bytes:{243u,290u}){SharedManagementTx e;auto wire=reply(4);auto pkt=reinterpret_cast<iwm_rx_packet*>(wire.data());
      assert(e.begin(5,6,17,4,100,uint16_t(bytes)));assert(!e.responseMatches(pkt,5,6,17));
      auto tx=reinterpret_cast<iwm_tx_resp*>(pkt->data);tx->byte_cnt=htole16(uint16_t(bytes));assert(e.responseMatches(pkt,5,6,17));
      tx->frame_ctrl=0;assert(!e.responseMatches(pkt,5,6,17));}
    {SharedManagementTx data;auto wire=reply(4);auto p=reinterpret_cast<iwm_rx_packet*>(wire.data());
     assert(!data.begin(5,6,17,4,100,80,0x88));assert(!data.begin(5,6,17,4,100,79,8));
     assert(data.begin(5,6,17,4,100,80,8));assert(!data.responseMatches(p,5,6,17));
     auto tx=reinterpret_cast<iwm_tx_resp*>(p->data);tx->byte_cnt=htole16(80);assert(!data.responseMatches(p,5,6,17));
     tx->frame_ctrl=htole16(8);assert(data.responseMatches(p,5,6,17));
     tx->frame_ctrl=htole16(0xd0);assert(!data.responseMatches(p,5,6,17));
     tx->frame_ctrl=htole16(8);data.owner.quarantine();assert(data.responseMatches(p,5,6,17));
     data.completed(p,200);assert(data.reclaimed==1 && !data.owner.pending);}
    uint8_t timed[44]={};ItlAwdl::actionWrite32(timed+32,0xffffff00);
    assert(SharedManagementTx::controlTimestampCurrent(timed,sizeof(timed),0x6d0));
    assert(!SharedManagementTx::controlTimestampCurrent(timed,sizeof(timed),0x6d1));
    assert(!SharedManagementTx::controlTimestampCurrent(timed,sizeof(timed),0xfffffeff));
    assert(!SharedManagementTx::controlTimestampCurrent(timed,40,0xffffff00));
    puts("PASS real API46 response ABI: identity, epoch, size, frame and SCD advance; quarantine retains DMA; late reply; duplicate rejection; repeated nonzero/wrapped slots");
}
