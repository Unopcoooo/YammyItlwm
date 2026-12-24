#include <cassert>
#include <cstring>
#include <cstdio>
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "coexistence-native-abi.hpp"
#pragma clang diagnostic pop
#include "ListenerRxObservation.hpp"
#include "ListenerTxProfile.hpp"
struct Host {struct {unsigned action;} awdlListenerContextTrace;};
struct Port {Host host={};Host *h=&host;unsigned action=0;bool band=false;bool twoGhz(){return band;}
#include "listener-management-filter-method.inc"
};
int main(){
 const uint8_t bssid[6]={0,0x25,0,0xff,0x94,0x73},own[6]={2,1,2,3,4,5};
 for(unsigned band=0;band<2;++band)for(unsigned action=1;action<=11;++action){
  Port p;p.action=action;p.band=band;iwm_mac_ctx_cmd original={};original.id_and_color=htole32(1);
  original.mac_type=htole32(action==11?6:2);original.tsf_id=htole32(1);original.cck_rates=htole32(15);original.ofdm_rates=htole32(0x15);
  memcpy(original.node_addr,own,6);memcpy(original.bssid_addr,own,6);auto command=original;p.configureMac(command);
  if(action==11){
   auto native=original;p.host.awdlListenerContextTrace.action=14;p.configureMac(native);
   assert(!memcmp(native.bssid_addr,bssid,6)&&le32toh(native.filter_flags)==7 && le32toh(command.filter_flags)==6);
  }
  const bool filtered=action==4 || action==6 || action==9 || action==10 || action==11;
  assert(ItlP2p::listenerManagementMode(action)==filtered);
  ItlP2p::ListenerRxObservation rx;rx.reset(5,6);rx.prepare(action,own);assert(rx.filterConfigured==filtered);
  if(filtered){assert((action==11?!memcmp(command.bssid_addr,"\xff\xff\xff\xff\xff\xff",6):!memcmp(command.bssid_addr,bssid,6)));assert(le32toh(command.filter_flags)==(IWM_MAC_FILTER_IN_CONTROL_AND_MGMT|IWM_MAC_FILTER_ACCEPT_GRP));
   memcpy(command.bssid_addr,original.bssid_addr,6);command.filter_flags=original.filter_flags;}
  if(action>=9){
   assert(le32toh(command.cck_short_preamble)==(band?0x20u:0u) && le32toh(command.short_slot)==0x10 && le32toh(command.qos_flags)==3);
   // Fixed Beta API46 wire vector, independent of the production builder.
   const uint8_t expected[40]={15,0,255,3,7,1,0,0,15,0,255,3,3,2,0,0,7,0,15,0,2,4,192,11,3,0,7,0,2,8,224,5,0,0,0,0,0,0,0,0};
   assert(!memcmp(command.ac,expected,sizeof(expected)) && ItlP2p::listenerTxProfileMatches(command,band));
   auto bad=command;bad.ac[1].fifos_mask=0;assert(!ItlP2p::listenerTxProfileMatches(bad,band));
   command.cck_short_preamble=command.short_slot=command.qos_flags=0;memset(command.ac,0,sizeof(command.ac));
  }
  assert(!memcmp(&command,&original,sizeof(command)));
 }
 uint8_t wire[48+40]={};wire[0]=40;wire[12]=3;wire[34]=6;
 auto frame=wire+48;frame[0]=0xd0;memset(frame+4,255,6);memcpy(frame+16,bssid,6);
 const uint8_t vendor[8]={127,0,0x17,0xf2,8,0x10,3,0};memcpy(frame+24,vendor,8);
 ItlP2p::ListenerRxObservation rx;rx.reset(5,6);rx.prepare(9,own);
 auto meta=[&]{return ItlAwdl::decodeRawRx(wire,sizeof(wire),true);};
 assert(rx.record(wire,sizeof(wire),meta(),true));assert(!rx.record(wire,sizeof(wire),meta(),false));
 frame[0]=0x80;assert(!rx.record(wire,sizeof(wire),meta(),true));
 frame[0]=0x08;frame[1]=2;assert(!rx.record(wire,sizeof(wire),meta(),true));
 frame[1]=0;frame[16]^=1;assert(!rx.record(wire,sizeof(wire),meta(),true));
 rx.prepare(11,own,true);wire[7]=0x11;
 assert(rx.nativeContextData(meta(),true,1,1));
 assert(!rx.nativeContextData(meta(),false,1,1) && !rx.nativeContextData(meta(),true,0,0));
 wire[34]=149;assert(!rx.nativeContextData(meta(),true,1,1));
 assert(ItlP2p::listenerRxFilter(2,14)==6 && ItlP2p::listenerRxFilter(6,13)==6);
 puts("PASS actual MAC filter builder: actions4/6/9 only, exact AWDL BSSID/bounded flags, TX action9 exact Beta EDCA/FIFO profile on both bands; other bytes unchanged; action9 AWDL quarantine preserves STA beacon/DS and no-lease routing");
}
