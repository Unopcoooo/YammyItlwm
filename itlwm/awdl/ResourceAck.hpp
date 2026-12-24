// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>
namespace ItlP2p {
// Physical command-ring slots, not an experiment/frame budget. Gate-only.
class ResourceAck {
    struct Entry {
        uint64_t ticket=0,dma=0;
        uint32_t generation=0,command=0,queue=0;
        bool observed=false,verified=false;
    } entries[256];
public:
    void invalidate(){for(auto &e:entries)e=Entry();}
    bool arm(uint64_t ticket,uint32_t generation,uint64_t dma,uint32_t command,
             unsigned queue,unsigned slot) {
        if(!ticket || !generation || !dma || slot>=256 || queue>=128)return false;
        auto &e=entries[slot];
        if(e.ticket){e.observed=true;e.verified=false;return false;}
        e.ticket=ticket;e.generation=generation;e.dma=dma;e.command=command;e.queue=queue;return true;
    }
    bool observe(uint32_t generation,uint64_t dma,unsigned queue,unsigned slot,
                 uint32_t command,bool emptySuccessfulReply) {
        if(slot>=256)return false;
        auto &e=entries[slot];
        if(!e.ticket || e.generation!=generation || e.dma!=dma || e.queue!=queue)return false;
        // A second or mismatched reply cannot strengthen the original evidence.
        if(e.observed){e.verified=false;return true;}
        e.observed=true;e.verified=e.command==command && emptySuccessfulReply;return true;
    }
    bool finish(uint64_t ticket,uint32_t generation,uint64_t dma,unsigned queue,unsigned slot) {
        if(!ticket || slot>=256)return false;
        auto &e=entries[slot];
        if(e.ticket!=ticket || e.queue!=queue)return false;
        const bool verified=e.generation==generation && e.dma==dma && e.observed && e.verified;
        e=Entry();return verified;
    }
};
}
