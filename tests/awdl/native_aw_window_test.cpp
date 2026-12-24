#include "NativeAwWindow.hpp"
#include "EngineState.hpp"
#include <assert.h>
#include <string.h>

int main(){
    ItlAwdl::NativeAwWindowTracker t;
    uint32_t gp2=0;
    uint16_t aw=0;
    assert(t.observe(1000,1000,gp2,aw));
    assert(gp2==1000&&aw==1);
    assert(!t.observe(1000,1100,gp2,aw));

    const uint32_t period=ItlAwdl::NativeSyncProfile::periodUs;
    assert(t.observe(1000,1000+period,gp2,aw));
    assert(gp2==1000+period&&aw==2);
    assert(t.observe(1000,1000+period*4,gp2,aw));
    assert(gp2==1000+period*4&&aw==5);
    assert(!t.observe(2000,1000,gp2,aw));

    ItlAwdl::NativeAwWindowTracker wrappedClock;
    uint32_t origin=UINT32_MAX-period/2;
    assert(wrappedClock.observe(origin,origin,gp2,aw)&&aw==1);
    assert(wrappedClock.observe(origin,origin+period,gp2,aw)&&gp2==origin+period&&aw==2);
    assert(!wrappedClock.observe(origin,origin,gp2,aw));

    ItlAwdl::NativeAwWindowTracker wrap;
    wrap.number=65534;
    assert(wrap.observe(0,0,gp2,aw)&&aw==65535);
    assert(wrap.observe(0,period,gp2,aw)&&aw==1);

    const uint64_t epoch=1000000000ULL;
    const uint64_t periodNs=uint64_t(period)*1000ULL;
    assert(ItlAwdl::NativeAwWindowTracker::nextBoundaryUs(epoch,epoch)==period);
    assert(ItlAwdl::NativeAwWindowTracker::nextBoundaryUs(epoch+periodNs/2,epoch)>=
           period/2-1);
    assert(ItlAwdl::NativeAwWindowTracker::nextBoundaryUs(epoch-1,epoch)==0);

    // C216 on 149 saw actual windows in slots 2 and 10; native checks slots 0 and 8.
    using Period=ItlAwdl::NativeTrafficPeriod;
    uint8_t sparse[400]={};
    sparse[5]=16;sparse[7]=3;
    sparse[16]=56;sparse[16+2*12]=149;sparse[16+8*12]=6;sparse[16+10*12]=149;
    ItlAwdl::NativeAwWindowTracker windows;
    Period check;
    auto window=[&](unsigned slot,unsigned ch,uint64_t now){
        windows.number=uint16_t(slot*4);windows.published(windows.number,uint8_t(ch),now);
    };
    const auto tick=Period::periodNs;
    auto now=epoch;
    window(2,149,now);
    assert(check.sample(windows,sparse,149,0,now)==Period::None);
    now+=tick;window(10,149,now);
    assert(check.sample(windows,sparse,149,100,now)==Period::None);
    now+=tick;window(2,149,now);
    assert(check.sample(windows,sparse,149,200,now)==Period::Baseline);
    assert(check.sample(windows,sparse,149,201,now+1000)==Period::None);
    now+=tick;window(10,149,now);
    assert(check.sample(windows,sparse,149,250,now)==Period::Evaluate);
    assert(check.sample(windows,sparse,149,250,now)==Period::None);
    // Discovery-only traffic without valid firmware windows cannot arm a new period.
    now+=3*tick;
    assert(check.sample(windows,sparse,149,251,now)==Period::CheckMode);
    check.finishQuietPeriod(false);
    window(2,149,now);
    assert(check.sample(windows,sparse,149,251,now)==Period::None);
    now+=tick;window(10,149,now);
    assert(check.sample(windows,sparse,149,260,now)==Period::Baseline);
    // A real native anchor, even on another channel, supersedes the fallback.
    now+=tick;window(8,6,now);window(10,149,now+1000);
    assert(check.sample(windows,sparse,149,300,now+1000)==Period::None);
    now+=2*tick;window(2,149,now);
    sparse[16]=149;
    assert(check.sample(windows,sparse,149,500,now)==Period::None);
    sparse[16]=56;
    assert(check.sample(windows,sparse,157,550,now)==Period::None);
    assert(check.sample(windows,sparse,149,550,now)==Period::None);
    now+=tick;window(10,149,now);
    assert(check.sample(windows,sparse,149,600,now)==Period::Baseline);
    now+=3*tick;window(2,149,now);
    assert(check.sample(windows,sparse,149,750,now)==Period::Baseline);

    // Let native finish its own idle timeout, then stop evaluating discovery windows.
    assert(check.needsPoll(750));
    now+=tick;window(10,149,now);
    assert(check.sample(windows,sparse,149,750,now)==Period::Evaluate);
    check.finishQuietPeriod(true);
    assert(check.needsPoll(750));
    // A delayed worker must rebaseline a quiet Data link; it cannot count a long gap as one period.
    now+=3*tick;window(10,149,now);
    assert(check.sample(windows,sparse,149,750,now)==Period::Baseline && check.needsPoll(750));
    now+=3*tick;
    assert(check.sample(windows,sparse,149,750,now)==Period::CheckMode);
    check.finishQuietPeriod(true);
    window(2,149,now);
    assert(check.sample(windows,sparse,149,750,now)==Period::Baseline);

    now+=tick;window(2,149,now);
    assert(check.sample(windows,sparse,149,750,now)==Period::Evaluate);
    check.finishQuietPeriod(false);
    assert(!check.needsPoll(750) && check.needsPoll(751));
    now+=tick;window(10,149,now);
    assert(check.sample(windows,sparse,149,751,now)==Period::Baseline);
    const uint8_t mac[6]={0xd2,0xe5,0x47,0xc1,0x89,0xd7};
    uint8_t event[36];
    ItlAwdl::encodeAvailabilityWindowStart(event,mac,0x12345678,7,6,0x8);
    assert(!memcmp(event+8,mac,6)&&!memcmp(event+14,mac,6));
    assert(event[0]==7&&event[1]==0);
    assert(event[20]==0x12&&event[21]==0x34&&event[22]==0x56&&event[23]==0x78);
    const uint8_t channel6[8]={6,0,0,0,8,0,0,0};
    assert(!memcmp(event+28,channel6,sizeof(channel6)));
    ItlAwdl::encodeAvailabilityWindowStart(event,mac,0x12345678,7,149,0x10);
    const uint8_t channel149[8]={149,0,0,0,0x10,0,0,0};
    assert(!memcmp(event+28,channel149,sizeof(channel149)));
}
