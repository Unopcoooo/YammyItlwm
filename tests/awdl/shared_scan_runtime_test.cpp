#include <cassert>
#include <cstdio>
#include <cstring>
#include "SharedScanPlan.hpp"
#include "coexistence-native-abi.hpp"
#include "ListenerTimeEvent.hpp"
#include "SharedNativeDiscovery.hpp"
#define AIRPORT_WCL 1
#define AIRPORT_VTD 1
#define IEEE80211_EVT_SCAN_FAILED 9
#define IEEE80211_EVT_SCAN_DONE 4
#define IEEE80211_EVT_SCAN_PROGRESS 10
#define IWM_SCAN_COMPLETE_UMAC 1
#define IWM_SCAN_OFFLOAD_COMPLETED 1
#define IWM_SCAN_ABORT_UMAC 2
#define IWM_LONG_GROUP 1
#define IWM_WIDE_ID(g,c) ((g)*256+(c))
#define SYNC_RESP_STRUCT(n,p,t) n=(t)p
constexpr int THREAD_TIMED_OUT=1,THREAD_AWAKENED=0,THREAD_UNINT=0,kMillisecondScale=1000000,kIOReturnError=-1;
constexpr unsigned IFF_RUNNING=1,IEEE80211_S_RUN=4,IEEE80211_F_BGSCAN=1,IEEE80211_F_DISABLE_BG_AUTO_CONNECT=2;
static void clock_interval_to_deadline(unsigned t,unsigned scale,uint64_t *out){*out=uint64_t(t)*scale;}
static uint64_t nowNs=1000000000;
static void clock_get_uptime(uint64_t *out){*out=nowNs;}
static void absolutetime_to_nanoseconds(uint64_t t,uint64_t *out){*out=t;}
constexpr unsigned IwmPassiveScanDwellTu=110,IWM_DEVICE_SYSTEM_TIME_REG=0,IWM_UCODE_TLV_API_ADAPTIVE_DWELL=1;
constexpr unsigned IWM_SCAN_ADWELL_MAX_BUDGET_DIRECTED_SCAN=100,IWM_SCAN_ADWELL_MAX_BUDGET_FULL_SCAN=300;
#define isset(bits,flag) ((bits)&(flag))
struct CTimeout{};
static bool timerReady=true;static unsigned timers=0;
static int timeout_add_msec(CTimeout **,int ms){assert(ms==132||ms==1||ms==46||ms==2000||ms==1500);++timers;return timerReady;}
struct Client {
 bool scanPending=true,scanSkipCompletion=false,scanCompleted=false;
 unsigned failed=0;struct Source {unsigned progress=0;void setTimeoutMS(unsigned n){assert(!n||n==20000);if(n)++progress;}}source,*scanSource=&source;
 void reset(){scanPending=true;scanSkipCompletion=scanCompleted=false;failed=0;source.progress=0;scanSource=&source;}
 void finishWCLScan(int result){assert(result==kIOReturnError);++failed;scanPending=false;}
 void event(unsigned code){switch(code){
#include "shared-scan-client.inc"
 default:break;}}
};
static Client *client=nullptr;
struct _ifnet {unsigned done=0,if_flags=IFF_RUNNING;};struct ieee80211_node{};
struct ieee80211com {
 unsigned ic_state=IEEE80211_S_RUN,ic_flags=0,ic_mgt_timer=0;
 bool ic_wcl_scan_requested=true,ic_wcl_scan_active=true,ic_wcl_scan_restricted=false;
 uint8_t ic_wcl_scan_ssid_length=0,ic_wcl_scan_ssid[32]={},ic_wcl_scan_channels[32]={};
 _ifnet ic_if;
 void (*ic_event_handler)(ieee80211com*,int,void*)=[](ieee80211com*,int code,void*){client->event(unsigned(code));};
};
struct iwm_softc {ieee80211com sc_ic;uint32_t sc_flags=0,sc_ucode_api=1;int sc_generation=7;unsigned ns_nstate=IEEE80211_S_RUN;};
static void ieee80211_end_scan(_ifnet *p){++p->done;client->event(IEEE80211_EVT_SCAN_DONE);}
struct iwm_umac_scan_complete {uint32_t uid;uint8_t last_schedule,last_iter,status,ebs_status;uint32_t time_from_last_iter,reserved;};
struct iwm_umac_scan_abort {uint32_t uid,flags;};
struct ItlIwm {
 iwm_softc com;
 bool dmaDetaching=false,quiet=true;
 struct {bool open=true;unsigned txCount=0,delivered=1;}awdlNativeDiscovery;
 struct {
  struct {unsigned intervalTu=0;}homeBeacon;
  bool active=true,stopping=false,retuning=false;uint64_t receiveServiceAtNs=0,uploadServiceAtNs=0;unsigned scanReceiveDeferrals=0,scanUploadDeferrals=0,windowDelayUs=0;
  unsigned backgroundScanDelay(decltype(awdlNativeDiscovery)&,unsigned,unsigned){return windowDelayUs;}
 }awdlSharedNative;
 bool awdlSharedNativeCurrent(bool){return true;}
 bool iwm_nic_lock(iwm_softc*){return true;}
 void iwm_nic_unlock(iwm_softc*){}
 unsigned iwm_read_prph(iwm_softc*,unsigned){return unsigned(nowNs/1000);}
 unsigned firmwareSubmissions=0;
 int submitError=0;
 bool awdlSharedScanQuiet(){return quiet;}
 int iwm_umac_scan(iwm_softc *sc,int background){
  assert(sc==&com && background==1 && awdlScanPlan.submitted && quiet);
  ++firmwareSubmissions;awdlScanUid=awdlScanPlan.uid;return submitError;
 }
 unsigned sharedBackgroundScanDelay();
 void resumeSharedBackgroundScan();
 void finishSharedBackgroundScan();
 ItlAwdl::SharedScanPlan awdlScanPlan;uint32_t awdlScanUid=0;
 uint32_t awdlScanLastReceivedUid=0,awdlScanLastStatus=0,awdlScanNotifications=0,awdlScanUidMismatches=0;
 unsigned scanPublications=0;void awdlScanPublish(){++scanPublications;}
 CTimeout timer,*awdlRescanTimer=&timer;int awdlRescanGeneration=0;
 bool awdlInScanCompletion=false;int awdlScanAdmission=0;
 struct {int control=0;}awdlListenerContextTrace;
 struct Gate {unsigned sleeps=0;int result=THREAD_TIMED_OUT;void commandWakeup(void*,bool){}
  int commandSleep(void*,uint64_t,int){++sleeps;return result;}}gate;
 Gate *getMainCommandGate(){return &gate;}
 void iwm_endscan(iwm_softc*);
 int iwm_umac_scan_abort(iwm_softc*);
 unsigned aborts=0;uint32_t abortUid=0;
 int iwm_send_cmd_pdu(iwm_softc*,unsigned,unsigned,size_t n,void *p){
  assert(n==sizeof(struct iwm_umac_scan_abort));auto c=static_cast<struct iwm_umac_scan_abort*>(p);
  assert(!c->flags);++aborts;abortUid=c->uid;return 0;
 }
 void receive(iwm_softc *sc,struct iwm_umac_scan_complete *pkt){switch(IWM_SCAN_COMPLETE_UMAC){
#include "shared-scan-rx.inc"
 default:break;}}
 bool retireOk=true;unsigned retired=0,newVisits=0;
 bool retireResidency(){++retired;return retireOk;}
 unsigned yieldOnce(){auto h=this;struct {enum class Exit {None,ScanYield};Exit residencyExit=Exit::None;unsigned stopReason=0;struct {uint16_t intervalTu=0;uint64_t sinceNs=1;}homeBeacon;}n;
  for(unsigned turn=0;turn<1;++turn){
#include "shared-scan-yield.inc"
   ++newVisits;
  }assert((n.residencyExit==decltype(n.residencyExit)::ScanYield)==(n.stopReason==7));return n.stopReason;
 }
};
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-variable"
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
#include "shared-scan-end.inc"
#include "shared-scan-abort.inc"
#include "shared-background-scan.inc"
#pragma clang diagnostic pop
static void begin(ItlIwm &h,iwm_softc &sc){
 uint8_t eligible[32]={};ItlAwdl::SharedScanPlan::add(eligible,6);ItlAwdl::SharedScanPlan::add(eligible,149);
 assert(h.awdlScanPlan.begin(7,eligible,true,true,false,0,nullptr,nullptr));
 assert(h.awdlScanPlan.prepare(true)&&h.awdlScanPlan.start());h.awdlScanUid=h.awdlScanPlan.uid;
 sc.sc_flags=IWM_FLAG_SCANNING;
}
int main(){
 Client c;client=&c;ItlIwm h;iwm_softc sc;begin(h,sc);
 struct iwm_umac_scan_complete p={};p.status=IWM_SCAN_OFFLOAD_COMPLETED;
 p.uid=0;h.receive(&sc,&p);assert(sc.sc_flags&&h.awdlScanPlan.submitted&&!sc.sc_ic.ic_if.done);
 assert(h.awdlScanNotifications==1&&h.awdlScanUidMismatches==1&&!h.awdlScanLastReceivedUid&&h.scanPublications==1);
 p.uid=h.awdlScanUid;h.receive(&sc,&p);assert(!sc.sc_flags&&h.awdlScanPlan.waiting&&!sc.sc_ic.ic_if.done&&!c.scanCompleted&&c.source.progress==1);
 const auto old=p.uid;assert(h.awdlScanPlan.prepare(true)&&h.awdlScanPlan.start());h.awdlScanUid=h.awdlScanPlan.uid;sc.sc_flags=IWM_FLAG_SCANNING;
 h.receive(&sc,&p);assert(sc.sc_flags&&!sc.sc_ic.ic_if.done);p.uid=h.awdlScanUid;
 assert(p.uid!=old);h.iwm_umac_scan_abort(&sc);assert(h.aborts==1&&h.abortUid==p.uid);
 h.receive(&sc,&p);assert(sc.sc_ic.ic_if.done==1&&!h.awdlScanPlan.active&&c.scanCompleted&&!c.failed);
 // A failed middle segment must never become a successful whole scan.
 c.reset();begin(h,sc);p.uid=h.awdlScanUid;p.status=2;h.receive(&sc,&p);
 assert(c.failed==1&&!c.scanCompleted&&!h.awdlScanPlan.active);
 // An old aborted scan cannot consume or fail its replacement WCL request.
 c.reset();c.scanSkipCompletion=true;begin(h,sc);p.uid=h.awdlScanUid;h.receive(&sc,&p);
 assert(!c.failed&&c.scanPending&&!c.scanSkipCompletion&&!c.scanCompleted);
 c.reset();begin(h,sc);p.uid=h.awdlScanUid;p.status=1;timerReady=false;h.receive(&sc,&p);
 assert(c.failed==1&&!c.scanCompleted&&!h.awdlScanPlan.active);timerReady=true;
 h.awdlScanPlan.yield=true;assert(h.yieldOnce()==0&&h.retired==1&&!h.newVisits&&h.gate.sleeps==1);
 h.retireOk=false;assert(h.yieldOnce()==7&&!h.newVisits);h.retireOk=true;h.gate.result=99;
 assert(h.yieldOnce()==8&&!h.newVisits);
 // The locationd use case: a WCL cache scan is logically pending across
 // physical segments. The AWDL lane is free during each inter-segment gap.
 ItlIwm bg;auto &sta=bg.com;auto &plan=bg.awdlScanPlan;
 uint8_t restricted[32]={};ItlAwdl::SharedScanPlan::add(restricted,6);ItlAwdl::SharedScanPlan::add(restricted,149);
 const auto queueBackground=[&](){
  c.reset();sta.sc_flags=0;sta.sc_ic.ic_flags=IEEE80211_F_BGSCAN|IEEE80211_F_DISABLE_BG_AUTO_CONNECT;
  sta.sc_ic.ic_wcl_scan_requested=sta.sc_ic.ic_wcl_scan_restricted=true;
  memcpy(sta.sc_ic.ic_wcl_scan_channels,restricted,32);
  assert(plan.begin(7,restricted,true,true,true,0,nullptr,restricted));plan.background=plan.waiting=true;
 };
 queueBackground();
 plan.yield=true;sta.sc_ic.ic_mgt_timer=5;bg.resumeSharedBackgroundScan();
 assert(!plan.yield && plan.waiting && !bg.firmwareSubmissions && c.scanPending);
 sta.sc_ic.ic_mgt_timer=0;bg.awdlSharedNative.homeBeacon.intervalTu=100;bg.resumeSharedBackgroundScan();
 assert(!plan.yield && plan.waiting && !bg.firmwareSubmissions && c.scanPending);
 bg.awdlSharedNative.homeBeacon.intervalTu=0;
 bg.awdlSharedNative.windowDelayUs=46000;bg.resumeSharedBackgroundScan();
 assert(!plan.yield&&!plan.submitted&&!sta.sc_flags&&!bg.firmwareSubmissions&&c.scanPending);
 bg.awdlSharedNative.windowDelayUs=0;
 // A fresh return packet protects the lane before firmware submission. New
 // traffic during the wait extends the quiet interval. Then the scan resumes.
 auto &native=bg.awdlSharedNative;
 bg.awdlNativeDiscovery.delivered=0; // First SYN queued, BSD input is still pending.
 native.receiveServiceAtNs=nowNs;bg.resumeSharedBackgroundScan();
 assert(!plan.yield&&!plan.submitted&&!bg.firmwareSubmissions&&native.scanReceiveDeferrals==1);
 bg.awdlNativeDiscovery.delivered=1;
 native.uploadServiceAtNs=nowNs+1500000000;
 nowNs+=2000000000;bg.resumeSharedBackgroundScan();
 assert(!plan.yield&&!sta.sc_flags&&native.scanReceiveDeferrals==1 && native.scanUploadDeferrals==1);
 nowNs+=1500000000;
 bg.quiet=false;bg.resumeSharedBackgroundScan();
 assert(plan.yield&&!sta.sc_flags&&!bg.firmwareSubmissions&&c.scanPending);
 bg.quiet=true;bg.resumeSharedBackgroundScan();
 assert(bg.firmwareSubmissions==1 && plan.accepts(6) && !plan.accepts(149));
 assert(sta.sc_flags==IWM_FLAG_BGSCAN && plan.submitted);
 p.uid=bg.awdlScanUid;bg.receive(&sta,&p);
 assert(plan.waiting&&!plan.yield&&!sta.sc_flags && sta.sc_ic.ic_flags&IEEE80211_F_BGSCAN);
 assert(c.source.progress==1 && !c.scanCompleted);
 const auto previous=p.uid;bg.resumeSharedBackgroundScan();
 assert(bg.firmwareSubmissions==2 && plan.accepts(149) && !plan.accepts(6));
 p.uid=previous;bg.receive(&sta,&p);assert(plan.submitted&&!c.scanCompleted);
 p.uid=bg.awdlScanUid;bg.receive(&sta,&p);assert(!plan.active&&c.scanCompleted);
 queueBackground();sta.sc_ic.ic_wcl_scan_requested=false;c.scanPending=false;
 bg.resumeSharedBackgroundScan();assert(!plan.active&&!sta.sc_ic.ic_flags&&!c.failed&&bg.firmwareSubmissions==2);
 queueBackground();bg.submitError=16;bg.resumeSharedBackgroundScan();
 assert(!plan.active&&!sta.sc_ic.ic_flags&&!sta.sc_flags&&c.failed==1&&!c.scanCompleted);
 const auto submissionsBeforeStop=bg.firmwareSubmissions;
 queueBackground();bg.awdlSharedNative.stopping=true;bg.quiet=false;
 bg.resumeSharedBackgroundScan();assert(!plan.active&&!sta.sc_ic.ic_flags&&c.failed==1&&bg.firmwareSubmissions==submissionsBeforeStop);
 puts("PASS production terminal callback/WCL replacement errors/abort UID/cooperative native yield; partial and stale completions do not finish a scan");
}
