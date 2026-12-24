// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>
#include <stddef.h>
namespace ItlP2p {
// Receipt for a single native GET_CURRENT query before allocating any radio resources.
struct ListenerMccQuery {
    uintptr_t thread=0;
    uint32_t generation=0,queue=Invalid,slot=Invalid,requestBytes=0,responseBytes=0,replies=0,error=0;
    uint64_t dma=0,startedNs=0,finishedNs=0,chubBefore=0,chubAfter=0;
    bool version3=false,attempted=false,verified=false;
    uint8_t request[sizeof(iwm_mcc_update_cmd)]={},response[256]={};
    bool arm(uintptr_t caller,uint32_t g,uint64_t d,bool v3,uint64_t now,uint64_t chub){
        if(thread || !caller || !g || !d)return false;
        *this={};thread=caller;generation=g;dma=d;version3=v3;startedNs=now;chubBefore=chub;attempted=true;return true;
    }
    bool permits(const iwm_host_cmd *c,uint32_t g,uint64_t d)const {
        const auto n=version3?sizeof(iwm_mcc_update_cmd):sizeof(iwm_mcc_update_cmd_v1);
        if(!thread || g!=generation || d!=dma || !c || c->id!=IWM_MCC_UPDATE_CMD ||
           c->flags!=IWM_CMD_WANT_RESP || c->len[1] || c->len[0]!=n || !c->data[0])return false;
        const auto p=static_cast<const uint8_t*>(c->data[0]);
        // Native Linux/IWM GET_CURRENT: ZZ argument is not an instruction to force NVM mode.
        if(p[0]!='Z' || p[1]!='Z' || p[2]!=IWM_MCC_SOURCE_GET_CURRENT)return false;
        for(size_t i=3;i<n;++i)if(p[i])return false;
        return true;
    }
    void begin(const iwm_host_cmd *c,uint32_t q,uint32_t index,uint32_t g,uint64_t d){
        if(slot!=Invalid || !permits(c,g,d) || q>=32 || index>=256)return;
        queue=q;slot=index;requestBytes=c->len[0];const auto p=static_cast<const uint8_t*>(c->data[0]);
        for(unsigned i=0;i<requestBytes;++i)request[i]=p[i];
    }
    void reply(const iwm_rx_packet *p,size_t bytes,uint32_t g,uint64_t d){
        if(!thread || !p || slot==Invalid || g!=generation || d!=dma || bytes<sizeof(*p) ||
           bytes>sizeof(response) || p->hdr.code!=IWM_MCC_UPDATE_CMD || p->hdr.qid!=queue ||
           p->hdr.idx!=slot || p->hdr.flags || iwm_rx_packet_payload_len(p)!=bytes-sizeof(*p))return;
        if(replies!=UINT32_MAX)++replies;responseBytes=uint32_t(bytes);
        const auto b=reinterpret_cast<const uint8_t*>(p);for(unsigned i=0;i<responseBytes;++i)response[i]=b[i];
    }
    bool finish(int nativeError,uint32_t g,uint64_t d,uint64_t now,uint64_t chub,bool decoded){
        error=uint32_t(nativeError);finishedNs=now;chubAfter=chub;
        const auto header=version3?sizeof(iwm_mcc_update_resp_v3):sizeof(iwm_mcc_update_resp_v1);
        verified=thread && !nativeError && g==generation && d==dma && slot!=Invalid && replies==1 &&
            responseBytes>=sizeof(iwm_rx_packet)+header && chubBefore==chubAfter && decoded;
        if(verified){
            const auto p=response+sizeof(iwm_rx_packet);
            const uint32_t status=uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
            const auto n=p+header-4;
            const uint32_t count=uint32_t(n[0])|(uint32_t(n[1])<<8)|(uint32_t(n[2])<<16)|(uint32_t(n[3])<<24);
            verified=status<=1 && count<=64 && responseBytes==sizeof(iwm_rx_packet)+header+count*4;
        }
        thread=0;return verified;
    }
};
}
