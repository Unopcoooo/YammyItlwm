#include "../../itlwm/awdl/TimingAudit.hpp"
#include <cassert>
#include <cstdio>
using namespace ItlAwdl;
static ChannelSequence channels() {
    ChannelSequence c={};c.count=16;c.steps=4;c.fill=0xffff;c.encoding=3;
    for(auto &e:c.entries)e.channel=6;
    return c;
}
static void replayPhone() {
    auto slots=channels();
    const uint8_t table[]={157,157,149,0,0,0,0,157,6,157,149,157,0,0,0,157};
    for(unsigned i=0;i<slots.count;++i)slots.entries[i]={table[i],uint8_t(table[i]==6?81:table[i]?128:0)};
    // C214, first fresh phone advertisement after a 1.508 s gap on the upload.
    SyncParameters prev={},next={};prev.awPeriod=next.awPeriod=16;prev.presenceMode=next.presenceMode=4;
    prev.nextAwSequence=44269;prev.txDownCounter=40;next.nextAwSequence=44361;next.txDownCounter=39;
    auto check=[&](uint32_t start,uint32_t gap,const SyncParameters &last,const ChannelSequence &channels,bool shared){
        TimingAudit clock;
        clock.observe(prev,slots,start,115,shared);
        clock.observe(last,channels,start+gap,115,shared);
        return clock;
    };
    constexpr uint32_t start=601878602,gap=1508230;
    const auto live=check(start,gap,next,slots,true);
    assert(live.consistent && live.streak==2 && live.residualUs==-122 && live.receivedGp2==603386832);
    const auto wrapped=check(UINT32_MAX-gap/2,gap,next,slots,true);
    assert(wrapped.consistent && wrapped.residualUs==live.residualUs);
    assert(!check(start,gap,next,slots,false).consistent);
    assert(!check(start,kPeerTimeoutUs+1,next,slots,true).compared);
    auto shifted=next;shifted.txDownCounter+=4;
    assert(check(start,gap,shifted,slots,true).reason==TimingReason::ResidualTooLarge);
    shifted=next;shifted.nextAwSequence+=8;
    assert(check(start,gap,shifted,slots,true).reason==TimingReason::CounterMismatch);
    auto changed=slots;changed.entries[2].auxiliary=125;
    auto partial=check(start,gap,next,changed,true);
    assert(!partial.consistent && partial.streak==1 && partial.reason==TimingReason::ScheduleChanged);
    assert(partial.stableSlots==0xfffb && partial.residualUs==-122);
    assert(!check(start,gap,shifted,changed,true).stableSlots);
    shifted=next;shifted.txDownCounter+=4;
    assert(!check(start,gap,shifted,changed,true).stableSlots);
    assert(!check(start,kPeerTimeoutUs+1,next,changed,true).stableSlots);
    partial.observe(next,changed,start+gap,115,true);
    assert(!partial.stableSlots && partial.reason==TimingReason::DuplicateTimestamp);
    changed.entries[2]=slots.entries[2];changed.entries[0].channel=40;
    assert(check(UINT32_MAX-gap/2,gap,next,changed,true).stableSlots==0xfffe);
    assert(check(start,uint32_t(-1024),next,slots,true).reason==TimingReason::ObservationStale);
}
int main() {
    replayPhone();
    SyncParameters s={};s.awPeriod=16;s.presenceMode=4;s.nextAwSequence=100;s.txDownCounter=32;
    auto c=channels();TimingAudit a;
    a.observe(s,c,100000);assert(a.streak==1&&!a.compared&&a.reason==TimingReason::FirstObservation);
    s.txDownCounter=31;a.observe(s,c,101024);assert(a.streak==2&&a.consistent&&a.residualUs==0&&a.gapUs==1024&&a.reason==TimingReason::Consistent);
    s.txDownCounter=30;a.observe(s,c,102048);assert(a.streak==3&&a.consistent);
    // One full advertised cycle can confirm a newly received shared-radio observation.
    auto qualified=a;
    auto next=s;next.nextAwSequence+=64;
    qualified.observe(next,c,102048+1048576,0,true);
    assert(qualified.consistent && qualified.streak==4);
    qualified=a;qualified.observe(next,c,102048+1048577,0,true);
    assert(qualified.consistent && qualified.residualUs==1);
    qualified=a;qualified.observe(next,c,102048+kPeerTimeoutUs+1,0,true);
    assert(!qualified.consistent && qualified.reason==TimingReason::ObservationStale);
    qualified=a;next.nextAwSequence+=4;
    qualified.observe(next,c,102048+1048576,0,true);
    assert(!qualified.consistent && qualified.streak==1);
    // C142 phone: 149 in slots 2 and 10. The first two samples can be half a cycle apart.
    auto sparse=c;for(unsigned i=0;i<16;++i)sparse.entries[i].channel=i==2 || i==10?149:0;
    TimingAudit first;first.observe(s,sparse,100000,112,true);
    auto later=s;later.nextAwSequence+=32;
    auto cold=first;cold.observe(later,sparse,624288,112,true);
    assert(cold.consistent && cold.streak==2 && !cold.residualUs);
    cold=first;cold.observe(later,sparse,624288,112,false);assert(!cold.consistent);
    cold=first;cold.observe(later,sparse,1148577,112,true);assert(!cold.consistent);
    cold=first;later.nextAwSequence+=4;cold.observe(later,sparse,624288,112,true);assert(!cold.consistent);
    PeerRocPlan p;uint32_t reason;
    assert(planImminentPeerRoc(a,s,c,102048,124000,p,reason));
    assert(p.channel==6&&p.boundaryGp2==132768&&p.waitUs==8768&&p.streak==3);
    assert(!planImminentPeerRoc(a,s,c,102048,102048,p,reason)&&reason==13);
    assert(!planImminentPeerRoc(a,s,c,102048,700000,p,reason)&&reason==11);
    c.entries[10].channel=153;
    assert(!planImminentPeerRoc(a,s,c,102048,124000,p,reason)&&reason==12);
    c=channels();a.observe(s,c,102048);assert(a.streak==3&&!a.consistent&&a.reason==TimingReason::DuplicateTimestamp); // duplicate adds nothing
    s.txDownCounter=29;a.observe(s,c,103072);assert(a.streak==4&&a.consistent);
    s.txDownCounter=1;a.observe(s,c,104096);assert(a.streak==1&&a.compared&&!a.consistent);
    // GP2 and 16-bit AW counter wrap; stable boundary/counter alignment.
    TimingAudit wrap;s.nextAwSequence=65532;s.txDownCounter=2;
    wrap.observe(s,c,0xfffff800u);s.txDownCounter=1;wrap.observe(s,c,0xfffffc00u);
    s.nextAwSequence=0;s.txDownCounter=64;wrap.observe(s,c,0);
    assert(wrap.streak==3&&wrap.consistent&&wrap.residualUs==0);
    // Changed channel schedule resets confidence, including same channel but auxiliary change.
    c.entries[0].auxiliary=1;s.txDownCounter=63;wrap.observe(s,c,1024);assert(wrap.streak==1&&wrap.reason==TimingReason::ScheduleChanged&&wrap.changedSlot==0);
    // Equal phase but a wrong AW counter must not pass the audit.
    TimingAudit bad;s.nextAwSequence=100;s.txDownCounter=32;bad.observe(s,channels(),100000);
    s.nextAwSequence=104;s.txDownCounter=31;bad.observe(s,channels(),101024);
    assert(bad.compared&&!bad.consistent&&bad.streak==1&&bad.reason==TimingReason::ResidualTooLarge);
    // Quantization can put the two next-boundary estimates on adjacent EAWs.
    TimingAudit edge;s.nextAwSequence=100;s.txDownCounter=1;edge.observe(s,channels(),100000);
    edge.observe(s,channels(),101025);assert(edge.consistent&&edge.residualUs==1025);
    // Long gap and malformed period do not authorize any plan.
    edge.observe(s,channels(),800000);assert(edge.streak==1&&!edge.compared&&edge.reason==TimingReason::ObservationStale);
    s.presenceMode=0;edge.observe(s,channels(),801000);assert(!edge.consistent&&edge.reason==TimingReason::PeriodChanged);
    auto r=measureRocAlignment(98000,110000,100000,65536);
    assert(r.before&&r.distanceUs==2000&&r.overlapUs==10000);
    r=measureRocAlignment(103000,115000,100000,65536);assert(!r.before&&r.distanceUs==3000&&r.overlapUs==12000);
    r=measureRocAlignment(70000,80000,100000,65536);assert(r.overlapUs==0);
    r=measureRocAlignment(0xfffffff0u,0x1000,0,65536);assert(r.before&&r.distanceUs==16&&r.overlapUs==4096);
    puts("timing audit/planner: consecutive phase/counter agreement, schedule change, stale/lead gates, GP2/AW wrap and overlap PASS");
}
