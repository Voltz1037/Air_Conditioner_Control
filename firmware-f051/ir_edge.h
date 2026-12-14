#pragma once
#include <stdint.h>

/* 26.5 us per four-sample window. A 256-entry ring covers both the middle
 * of a 13 ms mark and its trailing edge. Keep the rise separately. */
enum { IR_EDGE_HISTORY = 256 };
static unsigned ir_ticks_from_samples(unsigned n) { return (n * 53 + 16) / 32; }
static unsigned span_at(const uint16_t *h, unsigned i) { return h[i % IR_EDGE_HISTORY]; }

static unsigned stable_level(const uint16_t *h, unsigned first, unsigned off) {
    uint16_t p[6];
    for (unsigned i = 0; i < 6; ++i) {
        unsigned v = span_at(h, first+i), j=i;
        while (j && p[j-1] > v) {
            p[j] = p[j-1];
            --j;
        }
        p[j] = v;
    }
    if (p[0] <= off || 3u*p[0] < 2u*p[5])
        return 0;
    return p[2]+p[3]; /* twice the median */
}

/* Delay the decision until the original three-window detector confirms
 * a space. Only move the stored edge. No protocol or prescribed pulse width. */
static unsigned mark_shift_ticks(const uint16_t *h, const uint16_t *rise,
                                 unsigned end, unsigned width, unsigned off) {
    if (width < 10)
        return 0;
    if (width >= 12 && end > width) {
        unsigned half = (width+1)/2;
        if (half > IR_EDGE_HISTORY-6)
            half = IR_EDGE_HISTORY-6;
        unsigned mid = end-half;
        unsigned amp2 = stable_level(h, mid-3, off);
        if (amp2 >= 4*off) {
            /* Compare against 65% / 70% of the local median in 1/200 units. */
            unsigned level = amp2 * (amp2 >= 6000 ? 70u : 65u);
            unsigned i = 1;
            while (i < 4 && rise[i]*200u < level)
                ++i;
            unsigned j = end;
            while (j > mid+2 && end-j < 9 && span_at(h,j-1)*200u < level)
                --j;
            unsigned hi=span_at(h,j-1)*200u, lo=span_at(h,j)*200u;
            unsigned pre=rise[0]*200u;
            if (i < 4 && pre < level && hi >= level && lo < level) {
                /* Q10 linear interpolation. Both denominators strictly positive. */
                pre = rise[i-1]*200u;
                unsigned rf = ((level-pre)<<10)/(rise[i]*200u-pre);
                unsigned ff = ((hi-level)<<10)/(hi-lo);
                unsigned q = ((width-(end-j)-(i-1))<<10)+ff-rf;
                unsigned ticks = (q*53+4096)/8192;
                unsigned raw = ir_ticks_from_samples(width*4);
                return raw > ticks ? raw-ticks : 0;
            }
        }
    }
    /* Unstable, short or weak pulse: retain SW1's conservative half-level rule. */
    unsigned gate = stable_level(h,end-10,off)/4;
    if (!gate)
        return 0;
    if (gate < off)
        gate = off;
    unsigned back = 0;
    while (back < 3 && span_at(h,end-back-1) < gate)
        ++back;
    return ir_ticks_from_samples(back*4);
}
