// SPDX-License-Identifier: GPL-2.0-or-later
#include "NativeAbi.hpp"
#include "../../AirportItlwm/WCL/WCL.hpp"
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include <cstring>
using L=ItlAbi::Layout24H32;
int main(){
 uintptr_t a[500]={},b[500]={};
 for(unsigned i=0;i<500;++i)a[i]=b[i]=1+i;
 assert(L::matches("24H32",a,b));
 using C=L::Check;
 assert(L::check(true,false,false,0)==C::BuildPending);
 assert(L::canAdvertise(C::BuildPending) && L::canAdvertise(C::Verified));
 assert(L::check(true,true,true,0)==C::Verified);
 assert(L::check(true,true,false,0)==C::BuildMismatch);
 assert(L::check(false,true,true,0)==C::KernelMismatch);
 for(unsigned i=0;i<6;++i){
  unsigned index[]={299,352,380,420,460,499};
  b[index[i]]=0;
  assert(L::anchorMismatch(a,b)==(1u<<i));
  assert(L::check(true,false,false,1u<<i)==C::TableMismatch);
  b[index[i]]=a[index[i]];
 }
 for(C denied:{C::KernelMismatch,C::BuildMismatch,C::TableMismatch})assert(!L::canAdvertise(denied));
 assert(!L::matches(nullptr,a,b) && !L::matches("24H32a",a,b));
 assert(!L::matches("24H241",a,b) && !L::matches("25G241",a,b));
 for(unsigned i:{299u,352u,380u,420u,460u,499u}){
  b[i]=88;assert(!L::matches("24H32",a,b));b[i]=a[i];
 }
 alignas(8) uint8_t pm[40]={},priv[0x280c]={},header[56]={};
 const uint8_t *base=priv,*source=priv+0x2358;
 memcpy(pm+0x20,&base,8);memcpy(header+0x30,&source,8);
 L::Snapshot snap={};
 for(unsigned n=0;n<=1201;++n){
  uint16_t shortN=n;memcpy(header+40,&shortN,2);memcpy(priv+0x2808,&n,4);
  assert(!L::capture(pm,header,55,snap));
  assert(L::capture(pm,header,56,snap)==(n>0 && n<=1200));
  assert(snap.length==(n<=1200?n:0));
 }
 header[40]=5;header[41]=0;priv[0x2808]=5;priv[0x2809]=0;
 priv[0x2358]=9;assert(L::capture(pm,header,56,snap));
 priv[0x2358]=12;assert(snap.bytes[0]==9);
 priv[0x2808]=7;assert(!L::capture(pm,header,56,snap));
 source++;memcpy(header+0x30,&source,8);assert(!L::capture(pm,header,56,snap));
 memset(pm+0x20,0,8);assert(!L::capture(pm,header,56,snap));
 assert(!L::capture(nullptr,header,56,snap));
 alignas(8) uint8_t expansion[0x88]={};memcpy(expansion+0x78,&base,8);
 assert(L::takeLog<uint8_t>(expansion,0x78)==priv && !L::takeLog<uint8_t>(expansion,0x78));
 uint8_t registration[0x130]={},mac[6]={2,1,2,3,4,5};
 L::registration(registration,0x80,"awdl",7,mac);
 assert(registration[0x24]==128 && registration[0x28]==128 && registration[0x38]==7 && !memcmp(mac,registration+0x108,6));
 uint8_t req[0x1550]={};AirportWCL::ScanRequest scan;AirportWCL::JoinRequest join;
 req[0x40]=1;req[0x54]=1;req[0x5c]=6;req[0x60]=8;
 assert(!AirportWCL::decodeScan(req,0x63,scan) && AirportWCL::decodeScan(req,0x64,scan));
 assert(scan.channels[0]&(1<<6));
 {
  using W=ItlAbi::WclRequest;
  uint8_t list[W::ScanBytes]={};list[W::ScanType]=1;list[W::ScanNameCount]=2;
  auto e=list+W::ScanNames+W::NameStride;e[0]=1;e[4]=32;memset(e+8,0xab,32);
  assert(AirportWCL::decodeScan(list,sizeof(list),scan) && !scan.ssidLength && !scan.fromList);
  assert(!AirportWCL::decodeScan(list,W::ScanNames+2*W::NameStride-1,scan,true));
  assert(AirportWCL::decodeScan(list,sizeof(list),scan,true) && scan.fromList && scan.ssidLength==32 && scan.ssid[31]==0xab);
  for(unsigned busy=0;busy<16;++busy)
   assert(AirportWCL::replaceWildcardScan(scan,busy,true,false,true,false,0)==(busy==1));
  assert(!AirportWCL::replaceWildcardScan(scan,1,false,false,true,false,0));
  assert(!AirportWCL::replaceWildcardScan(scan,1,true,true,true,false,0));
  assert(!AirportWCL::replaceWildcardScan(scan,1,true,false,true,true,0));
  assert(!AirportWCL::replaceWildcardScan(scan,1,true,false,true,false,1));
  list[W::ScanType]=2;
  assert(AirportWCL::decodeScan(list,sizeof(list),scan,true) && !scan.fromList && !scan.ssidLength);
  list[W::ScanType]=1;e[4]=33;
  assert(!AirportWCL::decodeScan(list,sizeof(list),scan,true));
  list[W::ScanNameCount]=11;
  assert(!AirportWCL::decodeScan(list,sizeof(list),scan,true));
  list[W::SsidLength]=1;list[W::Ssid]=42;
  assert(AirportWCL::decodeScan(list,sizeof(list),scan,true) && scan.ssid[0]==42 && !scan.fromList);
 }
 req[0x214]=1;req[0x1c]=1;req[0x20]='a';req[0x21c]=2;req[0x228]=149;
 assert(!AirportWCL::decodeJoin(req,0x229,join) && AirportWCL::decodeJoin(req,0x22a,join));
 assert(join.channelSpec==149 && join.ssid[0]=='a');
 puts("PASS build pin, six anchors, 1202 sizes, snapshot, stop slots, registration, WCL boundaries");
}
