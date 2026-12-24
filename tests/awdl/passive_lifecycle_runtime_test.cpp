#include <cassert>
#include <cstdio>
#include "IbssLifecycleTrace.hpp"
static uint64_t nowNs=100;
static uint64_t itlAwdlRocNowNs(){return nowNs;}
static uintptr_t current_thread(){return 7;}
struct Counters {ItlIbss::ExperimentObservation ibss;};
struct Loop {bool gated=true;bool inGate(){return gated;}bool onThread(){return false;}};
struct ItlIwm {
 Counters *awdlProbeCounters=nullptr;Loop loop;
 struct {uint32_t faultSerial=0;} awdlBatch;
 struct {bool ownsRadio=false;uint32_t phase=0;} awdlIbssExclusive;
 struct {uint32_t sc_generation=5,sc_flags=57,ns_nstate=4;
  struct {uint32_t ic_state=4;bool ic_wcl_mac_reconfig=false;struct {uint32_t if_flags=1;} ic_if;} sc_ic;
 } com;
 Loop *getMainWorkLoop(){return &loop;}
 void awdlIbssPassiveTraceStart();
 void awdlIbssLifecycleSource(ItlIbss::LifeCode,uint32_t);
 void awdlIbssFirmwareFault(uint32_t,ItlIbss::FaultRead,const ItlIbss::FaultSnapshot &);
};
#include "IbssLifecycleTraceRuntime.hpp"
int main(){
 using D=ItlIbss::ExperimentObservation;using H=ItlIbss::ExperimentRows;
 static Counters counters;ItlIwm h;h.awdlIbssPassiveTraceStart();h.awdlProbeCounters=&counters;
 auto &d=counters.ibss;d.armLifecycle(nowNs,240000000000ull);
 assert(!d.lifecycleCaptures(nowNs)); // Reproduces the old manual-trial bug.
 h.awdlIbssLifecycleSource(ItlIbss::LifeCode::StopEnter,0);assert(d.control.cursor==0);
 h.awdlIbssPassiveTraceStart();assert(d.get(D::PassiveTrace)==1 && d.lifecycleCaptures(nowNs));
 assert(!d.get(D::Attempted) && !d.get(D::Armed) && !d.captureArmed);
 h.awdlIbssLifecycleSource(ItlIbss::LifeCode::IrqSwError,23);
 assert(d.get(D::LifecycleEvents)==1 && d.get(D::RecoveryFaults)==1 && d.control.cursor==1);
 H::Row row;assert(d.control.read(0,row) && row.v[H::Code]==uint32_t(ItlIbss::LifeCode::IrqSwError));
 ItlIbss::FaultSnapshot fault;fault.valid=1;fault.errorId=0x1234;
 h.awdlIbssFirmwareFault(0,ItlIbss::FaultRead::Valid,fault);
 assert(d.control.read(1,row) && row.v[H::Kind]==14 && row.v[H::Gp2]==0x1234);
 nowNs+=240000000000ull;assert(!d.lifecycleCaptures(nowNs));
 h.awdlIbssLifecycleSource(ItlIbss::LifeCode::StopEnter,0);assert(d.control.cursor==2);
 h.awdlIbssPassiveTraceStart();assert(d.lifecycleCaptures(nowNs));h.loop.gated=false;
 h.awdlIbssLifecycleSource(ItlIbss::LifeCode::StopEnter,0);
 assert(d.control.cursor==3 && d.get(D::LifecycleOffGate)==1 && !d.get(D::Attempted) && !d.get(D::Armed));
 puts("PASS actual passive lifecycle runtime: manual enable, bounded expiry/rearm, fault rows, off-gate observation, no active experiment arming");
}
