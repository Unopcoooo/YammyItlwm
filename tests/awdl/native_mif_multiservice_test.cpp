#include <cassert>
#include <cstring>
#include <vector>
#include <algorithm>
#include "NativeMifService.hpp"
#include "fixtures/native_mif_multiservice.hpp"
using namespace ItlAwdl;
using Bytes=std::vector<uint8_t>;
static bool offer(const Bytes &raw,NativeMifService &m){
 return m.offer(raw.data(),raw.size(),nativeMifMultiserviceIdentity,invalidateOob(),7,5,100);
}
static void le16(Bytes &b,size_t i,unsigned n){b[i]=uint8_t(n);b[i+1]=uint8_t(n>>8);}
int main(){
 const Bytes raw(nativeMifMultiservice,nativeMifMultiservice+sizeof(nativeMifMultiservice));
 NativeMifService m;assert(offer(raw,m)&&m.size==193&&m.accepted==1);
 Bytes expected;
 for(auto range:{std::pair<size_t,size_t>{141,16},{93,43},{157,27},{325,70},{507,37}})
  expected.insert(expected.end(),raw.begin()+range.first,raw.begin()+range.first+range.second);
 assert(expected.size()==m.size&&!memcmp(m.bytes,expected.data(),expected.size()));
 assert(!memcmp(raw.data(),nativeMifMultiservice,raw.size()));
 // Replay a follower template with a distinct measured root and parent.
 Bytes follower=raw;const uint8_t root[]={2,1,2,3,4,6},parent[]={2,1,2,3,4,7};
 memcpy(follower.data()+3,root,6);memcpy(follower.data()+9,parent,6);follower[19]=2;
 assert(!offer(follower,m));
 Bytes companion;
 for(auto range:{std::pair<size_t,size_t>{184,49},{233,92},{395,112}})
  companion.insert(companion.end(),raw.begin()+range.first,raw.begin()+range.first+range.second);
 const size_t sharedBytes=expected.size()+companion.size();
 assert(m.offer(follower.data(),follower.size(),nativeMifMultiserviceIdentity,invalidateOob(),7,5,100,true));
 assert(m.size==sharedBytes&&!memcmp(m.bytes,expected.data(),expected.size())&&!memcmp(m.bytes+expected.size(),companion.data(),companion.size()));
 {
  // Captured native encoding: the PTR label is uppercase, SRV/TXT owners are lowercase.
  const Bytes suffix={7,'_','a','s','q','u','i','c',0xc0,11};
  auto record=[](Bytes owner,uint8_t type,const Bytes &body){
   Bytes field={2,0,0,uint8_t(owner.size()+1),0};
   field.insert(field.end(),owner.begin(),owner.end());field.push_back(type);
   field.insert(field.end(),{uint8_t(body.size()),0,0,0});field.insert(field.end(),body.begin(),body.end());
   le16(field,1,field.size()-3);return field;
  };
  Bytes name={3,'a','b','c'};name.insert(name.end(),suffix.begin(),suffix.end());
  Bytes target={0,0,0,0,0xe4,0x63};target.insert(target.end(),raw.begin()+97,raw.begin()+136);
  const auto ptr=record(suffix,12,{3,'A','B','C',0xc0,0});
  const auto srv=record(name,33,target),txt=record(name,16,{0});
  Bytes extra;for(const auto &rr:{ptr,srv,txt})extra.insert(extra.end(),rr.begin(),rr.end());
  Bytes both=follower;both.insert(both.end(),extra.begin(),extra.end());
  auto shared=[&](const Bytes &input){return m.offer(input.data(),input.size(),nativeMifMultiserviceIdentity,invalidateOob(),7,5,100,true);};
  // A cold Rapport connection can be the only service registered by the native stack.
  Bytes clink(follower.begin(),follower.begin()+157);
  clink.insert(clink.end(),companion.begin(),companion.end());
  assert(shared(clink) && m.size==16+43+companion.size());
  assert(!memcmp(m.bytes,expected.data(),59) && !memcmp(m.bytes+59,companion.data(),companion.size()));
  const size_t srvStart=157+49+3;
  const size_t portAt=srvStart+2+dataLe16(clink.data()+srvStart)+8;
  assert(m.currentCompanionPort()==dataBe16(clink.data()+portAt) && m.currentCompanionPort());
  clink[portAt]=0xc1;clink[portAt+1]=0x23;
  assert(shared(clink) && m.currentCompanionPort()==0xc123);
  invalidateOob();assert(!m.currentCompanionPort());
  assert(!offer(clink,m) && !m.size && !m.currentCompanionPort());
  clink.resize(157);
  assert(!shared(clink) && !m.size);
  clink.insert(clink.end(),companion.begin(),companion.begin()+49);
  clink.back()=1; // Unsupported PTR target.
  assert(!shared(clink) && !m.size);
  assert(shared(both) && m.size==sharedBytes+extra.size() && m.quicPort);
  assert(!memcmp(m.bytes,expected.data(),expected.size()) && !memcmp(m.bytes+expected.size(),extra.data(),extra.size()));
  Bytes only(follower.begin(),follower.begin()+157);only.insert(only.end(),extra.begin(),extra.end());
  assert(shared(only) && !m.currentCompanionPort());only.back()=5;assert(!shared(only) && !m.size);
  // macOS withdraws QUIC PTR, TXT and SRV in separate native updates.
  Bytes withdrawing=follower;withdrawing.insert(withdrawing.end(),srv.begin(),srv.end());
  withdrawing.insert(withdrawing.end(),txt.begin(),txt.end());
  assert(shared(withdrawing) && m.size==sharedBytes+srv.size()+txt.size() && !m.quicPort);
  assert(!memcmp(m.bytes+expected.size(),srv.data(),srv.size()));
  withdrawing.resize(withdrawing.size()-txt.size());
  assert(shared(withdrawing) && m.size==sharedBytes+srv.size());
  // A browse-only template must not resurrect a withdrawn PTR.
  assert(std::search(m.bytes,m.bytes+m.size,ptr.begin(),ptr.end())==m.bytes+m.size);
  auto badTarget=withdrawing;badTarget.back()^=1;
  assert(!shared(badTarget) && !m.size);
  auto invalidCompanion=follower;
  invalidCompanion[395+3+2+dataLe16(invalidCompanion.data()+395+3)+4]=255; // TXT string exceeds its RDATA.
  assert(shared(invalidCompanion) && m.size==sharedBytes-112);
  assert(!memcmp(m.bytes,expected.data(),expected.size()));
  both[ both.size()-txt.size()+6 ]='x';assert(!shared(both));
  assert(shared(follower) && m.size==sharedBytes); // Withdrawal drops the QUIC registration.
 }
 memcpy(follower.data()+3,parent,6);
 assert(m.offer(follower.data(),follower.size(),nativeMifMultiserviceIdentity,invalidateOob(),7,5,100,true));
 assert(m.size==sharedBytes&&!memcmp(m.bytes,expected.data(),expected.size())&&!memcmp(m.bytes+expected.size(),companion.data(),companion.size()));
 follower[9]|=1;
 assert(!m.offer(follower.data(),follower.size(),nativeMifMultiserviceIdentity,invalidateOob(),7,5,100,true));
 memset(follower.data()+9,0,6);
 assert(!m.offer(follower.data(),follower.size(),nativeMifMultiserviceIdentity,invalidateOob(),7,5,100,true));
 // Other valid service records do not consume the AirDrop-only capacity.
 Bytes other=raw;other.insert(other.end(),raw.begin()+184,raw.begin()+325);
 assert(other.size()>224&&offer(other,m)&&m.size==193);
 std::vector<Bytes> records;
 for(size_t at=0;at<raw.size();){size_t n=3+dataLe16(raw.data()+at+1);records.emplace_back(raw.begin()+at,raw.begin()+at+n);at+=n;}
 std::reverse(records.begin(),records.end());Bytes reversed;for(auto &r:records)reversed.insert(reversed.end(),r.begin(),r.end());
 assert(offer(reversed,m)&&!memcmp(m.bytes,expected.data(),m.size));
 Bytes bad=raw;bad.insert(bad.end(),raw.begin()+157,raw.begin()+184);assert(!offer(bad,m)&&!m.size);
 bad=raw;bad.insert(bad.end(),raw.begin()+325,raw.begin()+395);assert(!offer(bad,m));
 bad=raw;bad.erase(bad.begin()+507,bad.end());assert(!offer(bad,m));
 bad=raw;bad.erase(bad.begin()+157,bad.begin()+184);assert(!offer(bad,m));
 bad=raw;bad[325+3+3]^=1;assert(!offer(bad,m)); // Different instance within AirDrop's namespace.
 bad=raw;bad[3]^=2;assert(!offer(bad,m));
 bad=raw;bad[233+3+42]=1;assert(!offer(bad,m)); // Foreign SRV's reserved container byte.
 // A valid oversized selected TXT still hits the original 224-byte bound.
 bad=raw;bad.insert(bad.end(),60,'1');le16(bad,508,94);le16(bad,507+3+18,72);bad[507+3+22]=71;
 assert(!offer(bad,m)&&!m.size);
 for(size_t n=0;n<raw.size();++n){Bytes truncated(raw.begin(),raw.begin()+n);assert(!offer(truncated,m));}
 assert(offer(raw,m));const auto revision=m.revision;
 uint8_t frame[600]={};frame[30]=3;auto copy=m;
 assert(copy.take(frame,40,sizeof(frame),7,5,101)==233);
 copy=m;assert(copy.take(frame,40,sizeof(frame),7,5,m.expires)==40);
 // Shared discovery retains a registered record across advertisement periods.
 copy=m;assert(copy.take(frame,40,sizeof(frame),7,5,m.expires,true)==233);
 assert(copy.size==m.size&&copy.take(frame,40,sizeof(frame),7,5,m.expires+1000000000,true)==233);
 assert(copy.take(frame,40,sizeof(frame),8,5,101,true)==40);
 assert(copy.take(frame,40,sizeof(frame),7,6,101,true)==40);
 invalidateOob();assert(copy.take(frame,40,sizeof(frame),7,5,101,true)==40);
 assert(!m.offer(raw.data(),raw.size(),nativeMifMultiserviceIdentity,revision,7,5,101));
}
