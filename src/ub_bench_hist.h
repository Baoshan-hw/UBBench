/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * Description: log2 histogram for ub_bench latency collection
 * Create: 2026-09-16
 */

#ifndef UB_BENCH_HIST_H
#define UB_BENCH_HIST_H

#include <stdint.h>
#include <string.h>
#include <stdbool.h>

#define HIST_SUB_BITS   9
#define HIST_MAX_MAG    28   // max 2^28 cycles (~111ms @2.4GHz), covers 8MB packets + tail spikes
#define HIST_SUB_NUM    (1 << HIST_SUB_BITS)
#define HIST_BUCKET_NUM (HIST_MAX_MAG * HIST_SUB_NUM)

typedef struct {
    uint32_t buckets[HIST_BUCKET_NUM];
    uint64_t total_count;
    uint64_t sum_delta;
    uint64_t min_delta;
    uint64_t max_delta;
} latency_hist_t;

static inline void hist_init(latency_hist_t *h)
{
    memset(h, 0, sizeof(*h));
    h->min_delta = (uint64_t)-1;
    h->max_delta = 0;
}

static inline void hist_reset(latency_hist_t *h)
{
    memset(h->buckets, 0, sizeof(h->buckets));
    h->total_count = 0;
    h->sum_delta = 0;
    h->min_delta = (uint64_t)-1;
    h->max_delta = 0;
}

static inline int hist_bucket_of(uint64_t delta)
{
    if (delta == 0) {
        return 0;
    }
    int mag = 63 - __builtin_clzll(delta);
    if (mag >= HIST_MAX_MAG) {
        mag = HIST_MAX_MAG - 1;
    }
    uint32_t sub_size = (1U << mag) >> HIST_SUB_BITS;
    if (sub_size == 0) {
        sub_size = 1;
    }
    int sub = (int)((delta - (1ULL << mag)) / sub_size);
    if (sub >= HIST_SUB_NUM) {
        sub = HIST_SUB_NUM - 1;
    }
    return mag * HIST_SUB_NUM + sub;
}

static inline void hist_add(latency_hist_t *h, uint64_t delta)
{
    h->buckets[hist_bucket_of(delta)]++;
    h->total_count++;
    h->sum_delta += delta;
    if (delta < h->min_delta) {
        h->min_delta = delta;
    }
    if (delta > h->max_delta) {
        h->max_delta = delta;
    }
}

/* Remove one sample with exactly this delta (inverse of hist_add).
 * Caller must guarantee this delta was previously added; defensive guards
 * keep the counts consistent otherwise. min/max are caller-managed. */
static inline void hist_remove(latency_hist_t *h, uint64_t delta)
{
    int idx = hist_bucket_of(delta);
    if (h->buckets[idx] == 0 || h->total_count == 0) {
        return;
    }
    h->buckets[idx]--;
    h->total_count--;
    h->sum_delta -= delta;
}

/* Track the three largest deltas seen so far (0 = unset). Exact values,
 * maintained at every hist_add call site. */
static inline void top3_update(uint64_t top[3], uint64_t delta)
{
    if (delta > top[0]) {
        top[2] = top[1];
        top[1] = top[0];
        top[0] = delta;
    } else if (delta > top[1]) {
        top[2] = top[1];
        top[1] = delta;
    } else if (delta > top[2]) {
        top[2] = delta;
    }
}

/* Drop the two largest samples from a merged histogram. top[0..2] must hold
 * the exact 1st..3rd largest deltas of ALL samples in h. Skipped when h
 * holds <= 2 samples or the tracker is inconsistent with h->max_delta
 * (fail-safe: report untrimmed). Afterwards avg/percentiles reflect the
 * trimmed sample set and max_delta is the third-largest value. */
static inline void hist_trim_top2(latency_hist_t *h, const uint64_t top[3])
{
    if (h->total_count <= 2 || top[0] != h->max_delta) {
        return;
    }
    hist_remove(h, top[0]);
    hist_remove(h, top[1]);
    h->max_delta = top[2];
}

static inline uint64_t hist_bucket_to_value(int bucket_idx)
{
    int mag = bucket_idx >> HIST_SUB_BITS;
    int sub = bucket_idx & (HIST_SUB_NUM - 1);
    uint32_t sub_size = (1U << mag) >> HIST_SUB_BITS;
    if (sub_size == 0) {
        sub_size = 1;
    }
    return (1ULL << mag) + (uint64_t)sub * sub_size;
}

uint64_t hist_percentile(const latency_hist_t *h, double pct);
void hist_merge(latency_hist_t *dst, const latency_hist_t *src);
double hist_avg(const latency_hist_t *h);

#endif
