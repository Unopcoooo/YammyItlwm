#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "coexistence-native-abi.hpp"
#include "ListenerTimeEvent.hpp"
#include "SharedFollowerWindow.hpp"
#include "SharedScanPlan.hpp"
using namespace ItlAwdl;
static uint64_t nowUs=0;
static constexpr unsigned kMillisecondScale=1000,kMicrosecondScale=1,IWM_SCHED_SCAN_WATCHDOG=20000;
static constexpr unsigned IWM_UCODE_TLV_API_ADAPTIVE_DWELL=1,IWM_SCAN_ADWELL_MAX_BUDGET_FULL_SCAN=300,IWM_SCAN_ADWELL_MAX_BUDGET_DIRECTED_SCAN=100;
static constexpr unsigned IWM_DEVICE_SYSTEM_TIME_REG=0;
static constexpr int THREAD_TIMED_OUT=1,THREAD_AWAKENED=0,THREAD_UNINT=0;
#define isset(bits,flag) ((bits)&(flag))
static void clock_get_uptime(uint64_t *out){*out=nowUs;}
static void clock_interval_to_deadline(unsigned n,unsigned scale,uint64_t *out){*out=nowUs+uint64_t(n)*scale;}
struct iwm_softc{unsigned sc_generation=7,sc_ucode_api=1;};
struct Harness {
 SharedScanPlan awdlScanPlan;bool dmaDetaching=false,nic=true,current=true,cancel=false;
 unsigned protectedSleeps=0,quietSleeps=0,wakes=0;uint64_t busyUntil=0,busyAfterProtected=0;
 struct {unsigned control=0;}awdlListenerContextTrace;
 struct Native {
  bool active=true,fresh=true;struct {uint32_t homePhy=ItlP2p::Invalid;}ticket;
  uint16_t slots=1u<<8;
  bool follower(uint32_t gp2,SharedFollowerWindow &r){
   if(!fresh)return false;
   r.slots=slots;r.aw=uint16_t((gp2/NativeSyncProfile::periodUs)*4);
   r.boundary=gp2-gp2%NativeSyncProfile::periodUs;return true;
  }
 }awdlSharedNative;
 bool awdlSharedNativeCurrent(bool){return current;}
 bool iwm_nic_lock(iwm_softc*){return nic;}
 void iwm_nic_unlock(iwm_softc*){}
 uint32_t iwm_read_prph(iwm_softc*,unsigned){return uint32_t(nowUs);}
 bool awdlSharedScanQuiet(){return nowUs>=busyUntil;}
 struct Gate {
  Harness *h;
  void commandWakeup(void*,bool){++h->wakes;}
  int commandSleep(void*,uint64_t deadline,int){
   assert(deadline>nowUs);
   if(h->awdlScanPlan.yield)++h->quietSleeps;else ++h->protectedSleeps;
   nowUs=deadline;
   if(!h->awdlScanPlan.yield)h->busyUntil=nowUs+h->busyAfterProtected;
   if(h->cancel)h->awdlScanPlan.clear();
   return THREAD_TIMED_OUT;
  }
 }gate{this};
 Gate *getMainCommandGate(){return &gate;}
 int run(iwm_softc *sc){auto &plan=awdlScanPlan;
#include "shared-scan-admission.inc"
  return 0;
 }
 void begin(){uint8_t bits[32]={};SharedScanPlan::add(bits,1);assert(awdlScanPlan.begin(7,bits,false,false,false,0,nullptr,nullptr));}
};
int main(){
 constexpr uint32_t period=NativeSyncProfile::periodUs,cycle=period*16;
 // Exhaust the whole cycle, including GP2/AW wrap. A passive/adaptive scan
 // and its normal RX admission must fit entirely outside the real common AW.
 for(uint16_t mask:{uint16_t(1u<<8),uint16_t(3u<<8),uint16_t(15104)})
  for(unsigned phase=0;phase<cycle;phase+=257){
   SharedFollowerWindow r;r.slots=mask;r.boundary=0xffff0000u;r.aw=uint16_t((phase/period)*4);
   const uint32_t gp2=r.boundary+phase%period,away=(300+64)*1024+4000;
   const auto delay=r.scanDelay(gp2,away);assert(delay<cycle);
   const unsigned start=phase+delay;
   for(unsigned t=0;t<away;t+=1024)assert(!(mask&(1u<<(((start+t)/period)%16))));
  }
 SharedFollowerWindow r;r.slots=0xffff;assert(!r.scanDelay(0,400000));
 r.slots=0;assert(!r.scanDelay(0,400000));r.slots=0xfffe;assert(!r.scanDelay(0,400000));
 r.slots=256;assert(!r.scanDelay(period,400000));
 for(unsigned start:{6u*period,8u*period,9u*period}){
  Harness h;iwm_softc sc;h.begin();nowUs=start;assert(!h.run(&sc));
  assert(h.awdlScanPlan.submitted&&h.awdlScanPlan.yield);
  if(start<9*period)assert(h.protectedSleeps&&h.wakes);
  else assert(!h.protectedSleeps);
 }
 // Quiescence itself can cross into the common visit: re-evaluate afterwards.
 {Harness h;iwm_softc sc;h.begin();nowUs=5*period;h.busyUntil=8*period;
  assert(!h.run(&sc)&&h.quietSleeps&&h.protectedSleeps&&h.awdlScanPlan.submitted);}
 {Harness h;iwm_softc sc;h.begin();h.cancel=true;nowUs=8*period;
  assert(h.run(&sc)==EBUSY&&!h.awdlScanPlan.active&&!h.awdlScanPlan.submitted);}
 // RX retirement can consume the only remaining off-channel gap repeatedly.
 // Scan progress must not depend on that phase accidentally changing.
 {Harness h;iwm_softc sc;h.begin();nowUs=8*period;h.awdlSharedNative.slots=15104;
  h.busyAfterProtected=(64+2*128)*1024;
  assert(!h.run(&sc)&&h.awdlScanPlan.submitted&&nowUs<8*period+2*cycle);}
 for(unsigned mode=0;mode<5;++mode){
  Harness h;iwm_softc sc;h.begin();nowUs=8*period;
  if(mode==0)h.awdlSharedNative.active=false;
  if(mode==1)h.awdlSharedNative.ticket.homePhy=0;
  if(mode==2)h.awdlSharedNative.fresh=false;
  if(mode==3)h.nic=false;
  if(mode==4)h.awdlSharedNative.slots=0xffff;
  assert(!h.run(&sc)&&!h.protectedSleeps&&h.awdlScanPlan.submitted);
 }
 puts("PASS sparse common-window scan admission, firmware budget/RX lead, wrapping clocks, actual quiescence recheck, cancellation and ordinary/dense scan progress");
}
