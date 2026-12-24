// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "DataFrames.hpp"
namespace ItlAwdl {
// A newer OOB request supersedes even an unsupported or off-gate update.
// Only this serial is shared across gates. Bytes belong to the gated session.
#if defined(KERNEL) || defined(ITL_TEST_KEXT_REVISION)
// Apple kext compilation can give an inline function's local static a
// translation-unit-local identity. Both the setter and TX worker must refer
// to the same externally defined object.
extern uint64_t gNativeMifRevision;
inline uint64_t &oobRevision(){return gNativeMifRevision;}
#else
inline uint64_t &oobRevision(){static uint64_t value=0;return value;}
#endif
inline uint64_t invalidateOob(){return __atomic_add_fetch(&oobRevision(),1,__ATOMIC_SEQ_CST);}
inline uint64_t currentOobRevision(){return __atomic_load_n(&oobRevision(),__ATOMIC_SEQ_CST);}
struct NativeMifService {
    static constexpr size_t LegacyBytes=224,TemplateBytes=1200;
    uint8_t bytes[TemplateBytes]={}; size_t size=0;
    uint64_t revision=0,expires=0,epoch=0;
    uint32_t generation=0,accepted=0,sent=0;
    uint16_t companionPort=0,quicPort=0;
    uint16_t currentCompanionPort()const{
        return companionPort && revision==currentOobRevision()?companionPort:0;
    }
    struct Field { const uint8_t *data=nullptr; size_t size=0; };
    static bool label(const uint8_t *s,size_t n){
        if(!n||n>63)return false;
        for(size_t i=0;i<n;i++)if(s[i]<=32||s[i]>=127||s[i]=='.')return false;
        return true;
    }
    static bool sameDnsLabel(const uint8_t *a,const uint8_t *b){
        if(*a!=*b)return false;
        for(unsigned i=1;i<=*a;++i){
            auto fold=[](uint8_t c){return c>='A'&&c<='Z'?c+32:c;};
            if(fold(a[i])!=fold(b[i]))return false;
        }
        return true;
    }
    // Called only for a length-checked native service-response container.
    static bool companionRecord(Field record,Field host,uint16_t &port){
        const uint8_t suffix[]={15,'_','c','o','m','p','a','n','i','o','n','-','l','i','n','k',0xc0,10};
        const auto v=record.data;
        const size_t end=2+size_t(dataLe16(v));
        const size_t nameBytes=end-3;
        if(nameBytes<sizeof(suffix)||memcmp(v+end-1-sizeof(suffix),suffix,sizeof(suffix)))return false;
        const size_t prefix=nameBytes-sizeof(suffix);
        const auto data=v+end+4;
        const size_t length=record.size-end-4;
        switch(v[end-1]){
        case 12:
            return !prefix && length>=4 && length==size_t(data[0])+3 && label(data+1,data[0]) &&
                   data[length-2]==0xc0 && data[length-1]==0;
        case 33:
        case 16:
            if(!prefix || prefix!=size_t(v[2])+1 || !label(v+3,v[2]))return false;
            if(v[end-1]==33){
                if(length!=6+host.size-1 || !dataBe16(data+4) || memcmp(data+6,host.data+1,host.size-1))return false;
                port=dataBe16(data+4);return true;
            }
            for(size_t offset=0;offset<length;){
                const size_t count=data[offset++];
                if(count>length-offset)return false;
                offset+=count;
            }
            return true;
        default:return false;
        }
    }
    // Accept only the native AirDrop profile verified on 24H32. The record
    // names use Apple's fixed compression tokens, not offsets into this buffer.
    bool offer(const uint8_t *raw,size_t n,const uint8_t *local,uint64_t rev,
               uint64_t search,uint32_t gen,uint64_t now,bool sharedLocalTemplate=false){
        size=0;companionPort=quicPort=0;
        if(!raw||!local||!search||!gen||!now||now>UINT64_MAX-200000000||
           n>TemplateBytes||!n||rev==0||rev!=currentOobRevision())return false;
        Field params,host,ptr,srv,txt,quicPtr,quicSrv,quicTxt;bool own=false,serviceRecords=false;
        for(size_t i=0;i<n;){
            if(n-i<3)return false;
            unsigned type=raw[i];size_t length=dataLe16(raw+i+1);
            if(length>n-i-3)return false;
            const uint8_t *v=raw+i+3;i+=3+length;
            if(type==24){
                if(own||length!=40)return false;
                // The bound local PeerManager supplies service records; its election tree can
                // change independently of the driver's follower clock. Never copy this TLV.
                if(!dataUnicast(v)||!dataUnicast(v+6))return false;
                if(!sharedLocalTemplate&&(memcmp(v,local,6)||memcmp(v+6,local,6)))return false;
                own=true;
            }
            if(type==6){
                if(params.data||length<9||length>41)return false;
                uint32_t mask=uint32_t(v[5])|uint32_t(v[6])<<8|uint32_t(v[7])<<16|uint32_t(v[8])<<24;unsigned entries=0;
                while(mask){mask&=mask-1;++entries;}
                if(length!=9+entries)return false;
                params={v,length};continue;
            }
            if(type==2)serviceRecords=true;
            if(type!=16&&type!=2)continue;
            Field *dst=&host;
            if(type==2){
                if(length<7)return false;
                size_t end=2+size_t(dataLe16(v));
                if(end<3||end+4>length||dataLe16(v+end)!=length-end-4||v[end+2]||v[end+3])return false;
                const auto rr=v[end-1];
                if(rr!=12&&rr!=33&&rr!=16)return false;
                // Native _asquic owners end in Apple's compressed _udp.local token.
                const uint8_t suffix[]={7,'_','a','s','q','u','i','c',0xc0,11};
                const size_t nameBytes=end-3;
                if(sharedLocalTemplate && nameBytes>=sizeof(suffix) &&
                   !memcmp(v+end-1-sizeof(suffix),suffix,sizeof(suffix))){
                    const size_t prefix=nameBytes-sizeof(suffix);
                    if(rr==12){
                        if(prefix || quicPtr.data)return false;
                        quicPtr={v,length};
                    }else{
                        if(!prefix || size_t(v[2])+1!=prefix || !label(v+3,v[2]))return false;
                        Field &field=rr==33?quicSrv:quicTxt;
                        if(field.data)return false;
                        field={v,length};
                    }
                    continue;
                }
                // A native snapshot may also contain Companion Link records.
                // Select the measured AirDrop type owner, not the first PTR.
                if(dataLe16(v)!=3||v[2]!=0xc0||v[3]!=7)continue;
                if(rr!=12)return false;
                dst=&ptr;
            }
            if(dst->data)return false;
            dst->data=v;dst->size=length;
        }
        if(!own||!params.data)return false;
        // A native zero-mask update explicitly withdraws services while retaining SUI.
        if(!host.data&&!serviceRecords&&params.size==9){
            size=params.size+3;memcpy(bytes,params.data-3,size);
            revision=rev;epoch=search;generation=gen;expires=now+200000000;++accepted;return true;
        }
        if(!host.data || (!sharedLocalTemplate && !ptr.data))return false;
        const auto h=host.data;
        if(host.size<5||h[0]!=3||size_t(h[1])+4!=host.size||!label(h+2,h[1])||
           h[host.size-2]!=0xc0||h[host.size-1]!=12)return false;
        auto body=[](Field f){return f.data+6+dataLe16(f.data);};
        if(ptr.data){
            const auto a=ptr.data;
            if(ptr.size<13||dataLe16(a)!=3||a[2]!=0xc0||a[3]!=7||
               size_t(a[9])+12!=ptr.size||!label(a+10,a[9])||a[ptr.size-2]!=0xc0||a[ptr.size-1])return false;
            const size_t key=1u+a[9]+2;
            for(size_t i=0;i<n;){
                const unsigned type=raw[i];const size_t length=dataLe16(raw+i+1);
                const uint8_t *v=raw+i+3;i+=3+length;
                if(type!=2)continue;
                const size_t end=2+size_t(dataLe16(v));const auto rr=v[end-1];
                if(rr==12)continue;
                // Keep only this PTR's instance in the AirDrop service namespace.
                if(end<5||v[end-3]!=0xc0||v[end-2]!=7)continue;
                if(dataLe16(v)!=key+1||length<key+7||memcmp(v+2,a+9,1u+a[9])||v[key]!=0xc0||v[key+1]!=7)return false;
                Field *dst=rr==33?&srv:&txt;
                if(dst->data)return false;
                dst->data=v;dst->size=length;
            }
            if(!srv.data||!txt.data)return false;
            const Field owners[]={srv,txt};
            for(Field f:owners){
                size_t key=1u+a[9]+2;
                if(dataLe16(f.data)!=key+1||f.size<key+7||memcmp(f.data+2,a+9,1u+a[9])||
                   f.data[key]!=0xc0||f.data[key+1]!=7)return false;
            }
            const auto r=body(srv);const auto text=body(txt);
            size_t rn=srv.size-size_t(r-srv.data),tn=txt.size-size_t(text-txt.data);
            if(rn!=6+host.size-1||memcmp(r,"\0\0\0\0",4)||!dataBe16(r+4)||memcmp(r+6,h+1,host.size-1))return false;
            if(tn<8||size_t(text[0])+1!=tn||memcmp(text+1,"flags=",6))return false;
            for(size_t i=7;i<tn;i++)if(text[i]<'0'||text[i]>'9')return false;
        }
        if(quicSrv.data || quicTxt.data || quicPtr.data){
            // Native withdrawal removes the PTR before its SRV and TXT.
            const uint8_t *instance=nullptr;
            if(quicPtr.data){
                instance=body(quicPtr);
                const size_t length=quicPtr.size-size_t(instance-quicPtr.data);
                if(length<4 || length!=size_t(instance[0])+3 || !label(instance+1,instance[0]) ||
                   instance[length-2]!=0xc0 || instance[length-1]!=0)return false;
            }
            const Field records[]={quicSrv,quicTxt};
            for(Field f:records){
                if(!f.data)continue;
                if(instance && !sameDnsLabel(instance,f.data+2))return false;
                const auto data=body(f);const auto length=f.size-size_t(data-f.data);
                if(f.data==quicSrv.data){
                    if(length!=6+host.size-1 || !dataBe16(data+4) || memcmp(data+6,h+1,host.size-1))return false;
                }else{
                    for(size_t offset=0;offset<length;){
                        const size_t count=data[offset++];
                        if(count>length-offset)return false;
                        offset+=count;
                    }
                }
            }
        }
        const Field fields[]={params,host,ptr,srv,txt,quicPtr,quicSrv,quicTxt};
        size_t total=0;for(const auto &f:fields)if(f.data)total+=f.size+3;
        if(total>(sharedLocalTemplate?sizeof(bytes):LegacyBytes))return false;
        for(const auto &f:fields)if(f.data){memcpy(bytes+size,f.data-3,f.size+3);size+=f.size+3;}
        // Keep the Companion Link records covered by this same native SUI.
        // The immutable input was checked above; selected TLVs are disjoint and fit in n bytes.
        if(sharedLocalTemplate){
            for(size_t offset=0;offset<n;){
                const auto tlv=raw+offset;
                const size_t length=dataLe16(tlv+1);
                if(tlv[0]==2 && companionRecord({tlv+3,length},host,companionPort)){
                    memcpy(bytes+size,tlv,length+3);
                    size+=length+3;
                }
                offset+=length+3;
            }
        }
        // A shared update may advertise only Companion Link. Require a validated
        // record before publishing its service parameters and hostname.
        if(!ptr.data && !quicPtr.data && size==total){size=0;return false;}
        if(quicPtr.data && quicSrv.data)quicPort=dataBe16(body(quicSrv)+4);
        revision=rev;epoch=search;generation=gen;expires=now+200000000;++accepted;return true;
    }
    // Shared MIFs repeat the current native registration until an OOB revision
    // invalidates it. Exclusive request consumption retains its short lifetime.
    size_t take(uint8_t *frame,size_t used,size_t capacity,uint64_t search,uint32_t gen,uint64_t now,bool registered=false){
        size_t count=size;if(!registered)size=0;
        if(!count||!frame||used>capacity||used<40||
           (frame[30]!=3&&!(registered&&frame[30]==0))||
           revision!=currentOobRevision()||epoch!=search||generation!=gen||
           (!registered&&(now>=expires||expires-now>200000000)))return used;
        // A PSF must not consume the peer's new SUI before its matching records arrive.
        if(capacity-used<count)return used;
        memcpy(frame+used,bytes,count);return used+count;
    }
};
}
