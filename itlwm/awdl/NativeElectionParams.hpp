// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "NativeAbi.hpp"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ItlAwdl {
constexpr size_t kNativeElectionParamsSize = ItlAbi::Layout24H32::ElectionBytes;
constexpr size_t kNativeElectionMetricSize = ItlAbi::Layout24H32::MetricBytes;
struct NativeElectionParams {
    uint8_t master[6] = {};
    uint32_t masterMetric = 0;
    uint32_t selfMetric = 0;
};
struct NativeElectionMetric {
    uint32_t metric = 0;
    bool overrideMetric = false;
};
inline uint32_t nativeElectionRead32(const uint8_t *p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 |
        uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
// The target PM resolves override policy first and forwards a nonzero metric.
inline bool parseNativeElectionMetric(const void *raw, size_t length,
                                      NativeElectionMetric &out) {
    out = {};
    if (!raw || length != kNativeElectionMetricSize) return false;
    const auto *p = static_cast<const uint8_t *>(raw);
    out.metric = nativeElectionRead32(p + ItlAbi::Layout24H32::Metric);
    out.overrideMetric = p[ItlAbi::Layout24H32::Override] != 0;
    return out.metric != 0;
}
// 24H32 programChipWithNewMaster builds this request; offsets are from the
// native caller and match its logged master/root/self metric values.
inline bool parseNativeElectionParams(const void *raw, size_t length,
                                      NativeElectionParams &out) {
    out = {};
    if (!raw || length != kNativeElectionParamsSize) return false;
    const auto *p = static_cast<const uint8_t *>(raw);
    memcpy(out.master, p + ItlAbi::Layout24H32::Master, 6);
    out.masterMetric = nativeElectionRead32(p + ItlAbi::Layout24H32::MasterMetric);
    out.selfMetric = nativeElectionRead32(p + ItlAbi::Layout24H32::SelfMetric);
    if (!out.masterMetric || !out.selfMetric || (out.master[0] & 1)) return false;
    uint8_t any = 0;
    for (unsigned i = 0; i < 6; ++i) any |= out.master[i];
    return any != 0;
}
}
