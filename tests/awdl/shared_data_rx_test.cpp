#include <cassert>
#include <cstring>
#include <vector>
#include "NativeDiscoverySession.hpp"
#include "SharedDataRx.hpp"
using namespace ItlAwdl;
static std::vector<uint8_t> wire(const std::vector<uint8_t> &frame,unsigned flags){
 std::vector<uint8_t> out(48+frame.size());out[0]=uint8_t(frame.size());out[1]=uint8_t(frame.size()>>8);
 out[3]=uint8_t(flags);out[7]=0x11;out[12]=3;out[34]=6;memcpy(out.data()+48,frame.data(),frame.size());return out;
}
int main(){
 const uint8_t local[]={2,1,2,3,4,5},peer[]={2,2,3,4,5,6};
 NativePeerKey dest;dest.generation=5;dest.epoch=9;memcpy(dest.mac,local,6);assert(nativePeerIpv6FromMac(local,dest.ip));
 uint8_t eth[88]={}, frame[128]={};size_t len=0;
 memcpy(eth,local,6);memcpy(eth+6,peer,6);eth[12]=0x86;eth[13]=0xdd;
 eth[14]=0x60;eth[19]=34;eth[20]=6;memcpy(eth+38,dest.ip,16);
 eth[54]=0xaa;eth[55]=0xbb;eth[56]=0x22;eth[57]=0x42;
 eth[58]=0x12;eth[61]=0x34;eth[66]=0x80;
 eth[74]=8;eth[75]=10;eth[76]=0x54;eth[79]=0x76;
 assert(encodeData(eth,sizeof(eth),peer,1,1,frame,sizeof(frame),len)==DataError::Ok);
 SharedRxTcpTrace boundaries;
 SharedRxTcpTrace::Row edge={100,0,123,0,1400,34567,0,0,149,0,0};
 boundaries.noteGap(edge);edge.stage=2;boundaries.noteGap(edge);
 edge.ns+=460000000;edge.stage=0;boundaries.noteGap(edge);edge.stage=2;boundaries.noteGap(edge);
 assert(boundaries.gapTotal==2 && boundaries.gaps[0].before.stage==0 && boundaries.gaps[1].after.stage==2);
 ++edge.port;edge.ns+=460000000;boundaries.noteGap(edge);assert(boundaries.gapTotal==2);
 SharedRxTcpTrace trace;RawRxMetadata m;m.gp2=77;m.status=3;m.channel=6;m.macPhyIndex=17;
 for(size_t n=0;n<len;++n)trace.append(frame,n,0,local,m,123,0);
 assert(!trace.total);
 trace.append(frame,len,0,local,m,123,0);
 assert(trace.total==1&&trace.rows[0].seq==0x12000034&&trace.rows[0].ts==0x54000076&&
    trace.rows[0].length==2&&trace.rows[0].port==0xaabb&&trace.rows[0].gp2==77);
 memmove(frame+26,frame+24,len-24);frame[24]=frame[25]=0;
 trace.append(frame,len+2,2,local,m,234,2);
 assert(trace.total==2&&trace.rows[1].seq==trace.rows[0].seq&&trace.rows[1].stage==2);
 trace.append(frame,len+2,2,local,m,250,7);trace.append(frame,len+2,2,local,m,251,8);
 assert(trace.exceptionTotal==2 && trace.exceptions[0].stage==7 && trace.exceptions[1].stage==8);
 for(unsigned i=0;i<trace.Capacity;++i)trace.append(frame,len+2,2,local,m,252,2);
 assert(trace.exceptionTotal==2 && trace.exceptions[0].seq==0x12000034);
 eth[56]=0xc0;eth[57]=0x2b;
 for(unsigned stage:{0u,2u,5u,6u}){
  unsigned before=trace.total;
  trace.appendTcp(eth+14,sizeof(eth)-14,m,253,stage,49196);
  assert(trace.total==before);
  trace.appendTcp(eth+14,sizeof(eth)-14,m,253,stage,49195);
  const auto &row=trace.rows[before%trace.Capacity];
  assert(trace.total==before+1 && row.seq==0x12000034 && row.port==0xaabb && row.stage==stage);
 }
 eth[56]=0x22;eth[57]=0x42;
 trace.total=2;
 NativeDiscoverySession active;active.sharedBsd=active.open=true;active.generation=5;
 auto &registered=active.peers[0];registered.key=dest;registered.published=registered.prepared=true;
 registered.lastUnicastNs=100;
 assert(active.recentPublishedUnicast(local,9,2000000100ULL));
 assert(!active.recentPublishedUnicast(peer,9,101) && !active.recentPublishedUnicast(local,8,101));
 assert(!active.recentPublishedUnicast(local,9,99) && !active.recentPublishedUnicast(local,9,2000000101ULL));
 registered.retiring=true;assert(!active.recentPublishedUnicast(local,9,101));
 // Zero-payload SYN-ACK from the service to the client's ephemeral port.
 eth[19]=32;eth[54]=0x22;eth[55]=0x42;eth[56]=0xcd;eth[57]=0x75;eth[67]=0x12;
 assert(encodeData(eth,sizeof(eth)-2,peer,2,2,frame,sizeof(frame),len)==DataError::Ok);
 trace.append(frame,len,0,local,m,345,0);
 assert(trace.total==3&&trace.rows[2].length==0&&trace.rows[2].port==52597&&trace.rows[2].tcpFlags==0x12);
 frame[len-32+12]=0xf0;
 trace.append(frame,len,0,local,m,346,0);assert(trace.total==3);
 std::vector<uint8_t> plain(80);size_t bytes=0;assert(nativePeerProbeFrame(dest,peer,1,1,plain.data(),plain.size(),bytes));
 for(bool pad:{false,true})for(bool amsdu:{false,true}){
  std::vector<uint8_t> frame=plain;
  if(amsdu){frame[0]=0x88;frame.insert(frame.begin()+24,{0x80,0});
   const uint8_t outer[]={0xaa,0xaa,3,0,0,0,0,56};frame.insert(frame.begin()+26,outer,outer+8);
   for(unsigned i=0;i<3;++i){auto x=frame[16+i];frame[16+i]=frame[21-i];frame[21-i]=x;}}
  const unsigned header=amsdu?26:24;
  if(amsdu)frame[24]|=0x70;
  if(pad)frame.insert(frame.begin()+header,{0,0});
  auto raw=wire(frame,(pad?0x20:0)|(amsdu?0x40:0));const auto original=raw;
  uint8_t out[kAwdlDataMax+10];size_t used=0;
  assert(sharedDataRx(raw.data(),raw.size(),decodeRawRx(raw.data(),raw.size(),true),out,sizeof(out),used));
  assert(raw==original&&used==frame.size()-(pad?2:0));
  NativeDiscoverySession session;assert(session.begin(1,9,5,local,1,4000000001ULL));session.open=true;session.removeDuplicatesRx=true;
  assert(session.receive(out,used,2,9,true));assert(session.received==1&&session.rxCount==1);
  assert(!session.receive(out,used,3,9,true)&&session.counts[session.Sequence]==1);
  const auto packet=session.rx[session.rxHead];assert(packet.length==54&&!memcmp(packet.bytes,local,6)&&!memcmp(packet.bytes+6,peer,6));
  memset(out,0,sizeof(out));assert(session.rx[session.rxHead].bytes[12]==0x86);
  for(size_t n=0;n<raw.size();++n)assert(!sharedDataRx(raw.data(),n,decodeRawRx(raw.data(),n,true),out,sizeof(out),used));
  assert(!sharedDataRx(raw.data(),raw.size(),decodeRawRx(raw.data(),raw.size(),true),raw.data(),raw.size(),used));
  assert(!sharedDataRx(raw.data(),raw.size(),decodeRawRx(raw.data(),raw.size(),true),out,20,used));
  for(unsigned at:{12u,13u,48u,49u,70u}){auto bad=raw;bad[at]^=at==12?3:at==13?1:at==48?0x20:at==49?0x40:1;
   assert(!sharedDataRx(bad.data(),bad.size(),decodeRawRx(bad.data(),bad.size(),true),out,sizeof(out),used));}
 }
}
