#include <cassert>
#include <cstring>
#include <cstdio>
#include <vector>
#include "coexistence-native-abi.hpp"
#include "CoexistenceObservation.hpp"
#include "ListenerMccQuery.hpp"
#include "MccChannelProfile.hpp"
using ItlP2p::ListenerMccQuery;
#include "IbssExperiment.hpp"
#include "Channel6Policy.hpp"
#include "NativeChannel.hpp"
struct TestChannel {unsigned ic_freq=0,ic_flags=0;};
struct ItlIwm {
 struct {bool active=true;}awdlSharedNative;
 struct {ItlIbss::ExperimentObservation ibss;} counters,*awdlProbeCounters=&counters;
 struct {struct {TestChannel ic_channels[256];}sc_ic;
  unsigned sc_generation=5;}com;
 uint64_t dmaEpoch=6;
 ItlAwdl::NativeChannelMask awdlNvmActive,awdlMccActive,awdlNvmUpper,awdlMccUpper,awdlMccPrimary20;
 struct {unsigned action=14;ListenerMccQuery permission;}awdlListenerContextTrace;
};
constexpr unsigned IEEE80211_CHAN_PASSIVE=0x200;
#include "native-channel-admission.inc"
static void peerChannelAdmission(){
 ItlIwm h;using D=ItlIbss::ExperimentObservation;auto &d=h.counters.ibss;
 d.set(D::MccProfileVersion,1);d.set(D::MccDecoded,1);d.set(D::MccGeneration,5);d.set(D::NvmChannelFlagsVersion,1);
 for(unsigned ch:{1u,6u,11u,44u,149u,157u,165u}){
  auto &c=h.com.sc_ic.ic_channels[ch];c.ic_freq=ch<=14?2407+5*ch:5000+5*ch;c.ic_flags=ch<=14?0x10080:0x10100;
  auto allowed=[&](){return transmitAllowed(&h,ch,false,ch!=6);};
  h.awdlMccPrimary20.set(ch,true);assert(allowed());
  assert(!transmitAllowed(&h,ch,false,true,false));
  h.awdlSharedNative.active=false;assert(!allowed());h.awdlSharedNative.active=true;
  ++h.com.sc_generation;assert(!allowed());--h.com.sc_generation;
  for(unsigned bit:{0x200u,0x80000u,0x200000u}){c.ic_flags|=bit;assert(!allowed());c.ic_flags&=~bit;}
  h.awdlMccPrimary20.set(ch,false);assert(!allowed());
 }
}
int main(){
 peerChannelAdmission();
 {
  uint8_t f[44]={};f[0]=0x80;memset(f+4,255,6);f[10]=f[16]=2;
  f[32]=100;f[34]=1;f[38]=1;f[39]=1;f[40]=0x0c;f[41]=3;f[42]=1;f[43]=149;
  assert(ItlIbss::apBeacon149(f,sizeof(f),149));
  assert(!ItlIbss::apBeacon149(f,sizeof(f),52));
  assert(!ItlIbss::apBeacon149(f,sizeof(f)-1,149));
  f[43]=153;assert(!ItlIbss::apBeacon149(f,sizeof(f),149));f[43]=149;
  f[0]=0x50;assert(!ItlIbss::apBeacon149(f,sizeof(f),149));f[0]=0x80;
  f[34]=2;assert(!ItlIbss::apBeacon149(f,sizeof(f),149));
 }
 for(unsigned widths=0;widths<8;++widths){
  const unsigned profile=0x141 | (widths<<9);
  assert(ItlIbss::mccPrimary20Profile(profile));
  assert(ItlIbss::mccPrimary20Profile(profile ^ (1u<<6)));
  for(unsigned bit:{0u,4u,7u,8u})assert(!ItlIbss::mccPrimary20Profile(profile^(1u<<bit)));
 }
 assert(ItlIbss::mccCountryIsAlpha(0x434e));
 assert(ItlIbss::mccCountryIsAlpha(0x4150));
 assert(!ItlIbss::mccBiosCountryShouldSend(0x4150));
 assert(!ItlIbss::mccBiosCountryShouldSend(0x3030));
 assert(ItlIbss::mccBiosCountryShouldSend(0x434e));
 assert(ItlIbss::mccBiosCountryShouldSend(0x4944));
 assert(!ItlIbss::mccCountryIsAlpha(0x3030));
 assert(!ItlIbss::mccCountryIsAlpha(0x434));
 assert(!ItlIbss::mccCountryIsAlpha(0x636e));
 assert(!ItlIbss::mccCountryIsAlpha(0x10000434eULL));
 {
  ItlIbss::MccChannelProfile m;
  m.decoded=true;m.generation=5;m.status=1;m.country=0x434e;m.present=4;m.flags149=0x741;
  assert(m.matches149ProbeProfile(5) && !m.permitsActiveIbss(149,5));
  assert(!m.matches149ProbeProfile(6));
  m.country=0x3030;assert(!m.matches149ProbeProfile(5));m.country=0x434e;
  m.flags149=0x751;assert(!m.matches149ProbeProfile(5));m.flags149=0x741;
  m.status=4;assert(!m.matches149ProbeProfile(5));
 }
 for(bool v3:{false,true})for(unsigned bad=0;bad<13;++bad){
  ListenerMccQuery q;assert(q.arm(123,5,6,v3,100,16));assert(!q.arm(123,5,6,v3,100,16));
  iwm_mcc_update_cmd request={};request.mcc=htole16(0x5a5a);request.source_id=IWM_MCC_SOURCE_GET_CURRENT;
  iwm_host_cmd cmd={};cmd.id=IWM_MCC_UPDATE_CMD;cmd.flags=IWM_CMD_WANT_RESP;cmd.data[0]=&request;cmd.len[0]=v3?sizeof(request):sizeof(iwm_mcc_update_cmd_v1);
  assert(q.permits(&cmd,5,6));assert(!q.permits(&cmd,6,6));assert(!q.permits(&cmd,5,7));
  auto wrong=cmd;wrong.flags=0;assert(!q.permits(&wrong,5,6));wrong=cmd;wrong.len[1]=1;assert(!q.permits(&wrong,5,6));
  for(uint8_t source:{uint8_t(0),uint8_t(2),uint8_t(5),uint8_t(9)}){request.source_id=source;assert(!q.permits(&cmd,5,6));}
  request.source_id=16;request.mcc=htole16(0x434e);assert(!q.permits(&cmd,5,6));request.mcc=htole16(0x5a5a);
  q.begin(&cmd,9,17,5,6);assert(q.slot==17 && q.queue==9 && q.requestBytes==cmd.len[0]);
  const size_t header=v3?sizeof(iwm_mcc_update_resp_v3):sizeof(iwm_mcc_update_resp_v1);
  std::vector<uint8_t> raw(sizeof(iwm_rx_packet)+header+51*4);auto p=reinterpret_cast<iwm_rx_packet*>(raw.data());
  p->len_n_flags=htole32(uint32_t(raw.size()-4));p->hdr.code=IWM_MCC_UPDATE_CMD;p->hdr.qid=9;p->hdr.idx=17;
  p->data[0]=1;p->data[4]='N';p->data[5]='C';p->data[7]=5;p->data[header-4]=51;
  if(bad==1)p->hdr.idx=18;if(bad==2)p->hdr.qid=8;if(bad==3)p->hdr.flags=1;
  if(bad==4)p->hdr.code^=1;if(bad==5)p->len_n_flags-=1;
  if(bad==6)p->data[0]=2;if(bad==7)p->data[header-4]=52;
  q.reply(p,raw.size(),bad==8?6:5,6);if(bad==9)q.reply(p,raw.size(),5,6);
  const bool ok=q.finish(bad==10?6:0,5,bad==11?7:6,200,bad==12?17:16,true);
  assert(ok==(bad==0));assert(!q.thread);
  if(ok)assert(q.responseBytes==raw.size() && !memcmp(q.response,raw.data(),raw.size()));
 }
 ListenerMccQuery stale;assert(stale.arm(123,5,6,true,100,16));assert(!stale.finish(0,5,6,200,16,false));
 puts("PASS native MCC ABI, GET_CURRENT-only permission, exact slot/reply capture, country-setting refusal, duplicate/stale/error/CHUB invalidation");
}
