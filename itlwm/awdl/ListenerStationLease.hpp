// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2020  钟先耀
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */
/*    $OpenBSD: if_iwx.c,v 1.45 2020/10/11 07:05:28 mpi Exp $    */

/*
 * Copyright (c) 2014, 2016 genua gmbh <info@genua.de>
 *   Author: Stefan Sperling <stsp@openbsd.org>
 * Copyright (c) 2014 Fixup Software Ltd.
 * Copyright (c) 2017, 2019, 2020 Stefan Sperling <stsp@openbsd.org>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

/*-
 * Based on BSD-licensed source modules in the Linux iwlwifi driver,
 * which were used as the reference documentation for this implementation.
 *
 ******************************************************************************
 *
 * This file is provided under a dual BSD/GPLv2 license.  When using or
 * redistributing this file, you may do so under either license.
 *
 * GPL LICENSE SUMMARY
 *
 * Copyright(c) 2017 Intel Deutschland GmbH
 * Copyright(c) 2018 - 2019 Intel Corporation
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of version 2 of the GNU General Public License as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * BSD LICENSE
 *
 * Copyright(c) 2017 Intel Deutschland GmbH
 * Copyright(c) 2018 - 2019 Intel Corporation
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 *  * Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *  * Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in
 *    the documentation and/or other materials provided with the
 *    distribution.
 *  * Neither the name Intel Corporation nor the names of its
 *    contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 *****************************************************************************
 */

/*-
 * Copyright (c) 2007-2010 Damien Bergamini <damien.bergamini@free.fr>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#pragma once
#include "SharedMacResources.hpp"
#include "ListenerContextTrace.hpp"
namespace ItlP2p {
// One deliberately fixed IWM monitor lane: station2 / DQA queue2. No DMA or TX.
// Gate-only station state; the queue writer exclusion also covers native init workers.
class ListenerStationLease {
    uint32_t lane=0; // atomic: 0 idle, 1 native writer, 2 host lease, 3 image initialization
    bool queuePristine=false;
    uint32_t generation=0;uint64_t dma=0,owner=0;
    uint32_t queueState=0; // 0 untouched, 1 uncertain, 2 enabled, 3 disabled
    bool absent=false,present=false,held=false;Completion proof=Completion::Ambiguous;
public:
    bool initialize(uint32_t g,uint64_t d) {
        uint32_t expected=0;
        if(held || !g || !d || !__atomic_compare_exchange_n(&lane,&expected,3,false,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST))return false;
        queueState=0;generation=g;dma=d;absent=true;present=false;proof=Completion::InitialImage;
        __atomic_store_n(&queuePristine,true,__ATOMIC_SEQ_CST);
        __atomic_store_n(&lane,0,__ATOMIC_SEQ_CST);return true;
    }
    void invalidate(){absent=false;present=false;proof=Completion::Ambiguous;__atomic_store_n(&queuePristine,false,__ATOMIC_SEQ_CST);}
    bool pristine(uint32_t g,uint64_t d) const {
        return generation==g && dma==d && absent && !present && !held &&
            __atomic_load_n(&queuePristine,__ATOMIC_SEQ_CST) && !__atomic_load_n(&lane,__ATOMIC_SEQ_CST);
    }
    bool acquire(const SharedMacResources::Ticket &t,bool ringIdle) {
        if(!t.valid() || !t.separate || !ringIdle || !pristine(t.generation,t.dmaEpoch))return false;
        uint32_t expected=0;
        if(!__atomic_compare_exchange_n(&lane,&expected,2,false,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST))return false;
        if(!__atomic_load_n(&queuePristine,__ATOMIC_SEQ_CST)){__atomic_store_n(&lane,0,__ATOMIC_SEQ_CST);return false;}
        owner=t.serial;held=true;queueState=0;return true;
    }
    bool owns(const SharedMacResources::Ticket &t) const {
        return held && t.valid() && t.serial==owner && t.generation==generation && t.dmaEpoch==dma;
    }
    uint32_t queueEvidence()const{return queueState;}
    bool queueClear()const{return queueState==0 || queueState==3;}
    bool setupQueueReady(const SharedMacResources::Ticket &t)const{return owns(t)&&absent&&!present&&queueClear();}
    bool suspended(const SharedMacResources::Ticket &t)const {
        return owns(t) && absent && !present && queueState==3 && proof==Completion::FirmwareAck;
    }
    bool beginQueue(const SharedMacResources::Ticket &t){if(!owns(t)||(!present&&!absent))return false;queueState=1;return true;}
    void finishQueue(const SharedMacResources::Ticket &t,bool enable,bool verified){
        if(owns(t))queueState=verified?(enable?2:3):1;
    }
    Completion evidence()const{return proof;}
    bool blocks(const SharedMacResources::Ticket &t) const{return owns(t);}
    bool confirmedPresent(const SharedMacResources::Ticket &t) const{return owns(t) && present;}
    void completed(const SharedMacResources::Ticket &t,bool add,bool exactReply) {
        if(!owns(t))return;
        absent=!add && exactReply;present=add && exactReply;
        proof=exactReply?(add?Completion::StatusAccepted:Completion::FirmwareAck):Completion::Ambiguous;
    }
    bool release(const SharedMacResources::Ticket &t,bool ringIdle) {
        if(!owns(t) || !queueClear() || !absent || present || !ringIdle || __atomic_load_n(&lane,__ATOMIC_SEQ_CST)!=2)return false;
        held=false;owner=0;__atomic_store_n(&lane,0,__ATOMIC_SEQ_CST);return true;
    }
    void foreignQueueMutation(){__atomic_store_n(&queuePristine,false,__ATOMIC_SEQ_CST);}
    void foreignStationMutation(){if(!held){absent=false;present=false;proof=Completion::Ambiguous;}}
    bool hardwareStopped(uint64_t newDma) {
        if(!held || newDma<=dma)return false;
        held=false;owner=0;invalidate();__atomic_store_n(&lane,0,__ATOMIC_SEQ_CST);return true;
    }
    // Native queue helpers write registers before sending SCD_QUEUE_CFG.
    // Keep exclusion until the entire helper exits; never clear a writer on reset.
    class QueueWriter {
        ListenerStationLease &r;bool target,entered=false,borrowed=false;
    public:
        QueueWriter(ListenerStationLease &p,bool relevant,bool authorizedOwner=false):r(p),target(relevant) {
            if(!target)return;
            if(authorizedOwner && r.held && (r.present || r.absent) && r.queueState==1 && __atomic_load_n(&r.lane,__ATOMIC_SEQ_CST)==2){borrowed=true;return;}
            uint32_t expected=0;
            entered=__atomic_compare_exchange_n(&r.lane,&expected,1,false,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST);
            if(entered)__atomic_store_n(&r.queuePristine,false,__ATOMIC_SEQ_CST);
        }
        explicit operator bool()const{return !target || entered || borrowed;}
        ~QueueWriter(){if(entered)__atomic_store_n(&r.lane,0,__ATOMIC_SEQ_CST);}
        QueueWriter(const QueueWriter&)=delete;QueueWriter&operator=(const QueueWriter&)=delete;
    };
};
// Adapted command construction: IWM power.cpp::iwm_add_sta_cmd monitor branch;
// ForbiddenItlwm 3e8d16c3 ItlIwx.cpp::awdlCoexTxSetup. Original files GPL-2.0+.
// C9 leaves the queue mask zero; C10 explicitly maps its reserved queue2. Neither submits frames.
inline size_t listenerStation(iwm_add_sta_cmd &c,const SharedMacResources::Ticket &t,bool staType,bool queue=false) {
    if(!t.valid() || !t.separate || (t.role!=2 && t.role!=6))return 0;
    c={};c.sta_id=2;c.mac_id_n_color=htole32(t.mac);
    // Zero wildcard matches native IWM monitor, Beta and Forbidden's internal station.
    if(t.role==6)for(auto &v:c.addr)v=0xff;
    c.tid_disable_tx=htole16(0xffff);if(queue)c.tfd_queue_msk=htole32(1u<<2);
    c.station_flags_msk=htole32(IWM_STA_FLG_FAT_EN_MSK|IWM_STA_FLG_MIMO_EN_MSK);
    if(staType)c.station_type=IWM_STA_GENERAL_PURPOSE;
    return staType?sizeof(c):sizeof(iwm_add_sta_cmd_v7);
}
}

namespace ItlP2p {
inline bool listenerStationReply(const ListenerCommandRecord &r,const SharedMacResources::Ticket &t,bool add,uint32_t expectedStatus=IWM_ADD_STA_SUCCESS) {
    // API46 REMOVE_STA is a synchronous native completion (IWM/Linux use no status request).
    // This firmware returns either an empty ACK or the observed four zero trailer bytes.
    const bool removeTrailer=!add && r.responseCopied==sizeof(iwm_rx_packet)+4;
    const unsigned payload=(add || removeTrailer)?4:0;
    const unsigned bytes=sizeof(iwm_rx_packet)+payload;
    if(r.nativeError || r.responseCount!=1 || r.queue==Invalid || r.slot==Invalid ||
       r.generationBefore!=t.generation || r.generationAfter!=t.generation ||
       r.dmaBefore!=t.dmaEpoch || r.dmaAfter!=t.dmaEpoch || r.responseCopied!=bytes || r.responseLength!=bytes)return false;
    const auto pkt=reinterpret_cast<const iwm_rx_packet*>(r.response);
    if(pkt->hdr.flags || pkt->hdr.code!=(add?IWM_ADD_STA:IWM_REMOVE_STA) || pkt->hdr.qid!=r.queue ||
       pkt->hdr.idx!=r.slot || iwm_rx_packet_payload_len(pkt)!=payload)return false;
    if(add){uint32_t status=0;auto p=reinterpret_cast<uint8_t*>(&status);
        for(unsigned i=0;i<4;++i)p[i]=pkt->data[i];
        return (le32toh(status)&IWM_ADD_STA_STATUS_MASK)==expectedStatus;}
    if(removeTrailer)for(unsigned i=0;i<4;++i)if(pkt->data[i])return false;
    return true;
}
}

namespace ItlP2p {
// Native IWM monitor parameters; disable uses the existing PeerCommands pattern with explicit STA2.
inline iwm_scd_txq_cfg_cmd listenerQueueCommand(bool enable,uint32_t role=2) {
    iwm_scd_txq_cfg_cmd c={};c.sta_id=2;c.scd_queue=2;c.tid=8;c.enable=enable?1:0;
    if(enable){c.window=64;c.tx_fifo=role==6?3:1;}return c;
}
inline bool listenerQueueReply(const ListenerCommandRecord &r,const SharedMacResources::Ticket &t) {
    if(r.command!=IWM_SCD_QUEUE_CFG || r.length!=sizeof(iwm_scd_txq_cfg_cmd) || r.flags ||
       r.nativeError || r.responseCount!=1 || r.slot==Invalid || r.queue==Invalid ||
       r.generationBefore!=t.generation || r.generationAfter!=t.generation ||
       r.dmaBefore!=t.dmaEpoch || r.dmaAfter!=t.dmaEpoch ||
       r.responseCopied!=r.responseLength || (r.responseCopied!=8 && r.responseCopied!=12))return false;
    const auto p=reinterpret_cast<const iwm_rx_packet*>(r.response);
    if(p->hdr.flags || p->hdr.code!=IWM_SCD_QUEUE_CFG || p->hdr.idx!=r.slot || p->hdr.qid!=r.queue ||
       iwm_rx_packet_payload_len(p)!=r.responseCopied-8)return false;
    if(r.responseCopied==8)return true; // Native synchronous empty completion.
    const auto c=reinterpret_cast<const iwm_scd_txq_cfg_cmd*>(r.payload);
    return p->data[0]==c->token && p->data[1]==c->sta_id && p->data[2]==c->tid && p->data[3]==c->scd_queue;
}
}
