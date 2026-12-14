#pragma once
#include "board.h"
#include <string.h>

/* Measured Skyworth receiver family. All stored durations are in 4 us ticks.
 * Decode the interval from each rising edge to the next, so delayed falling
 * edges cancel. Only synthesize a frame after validating the whole payload.
 * The caller supplies a separate scratch Wave. Never edit the stored capture.
 */
static bool skyworth_timed_copy(const Wave *in, Wave *out) {
    enum { leader = 4500 / 4, unit = 560 / 4, main_edges = 67 };
    if (in == out || in->n < main_edges || in->n > MAX_EDGES || !(in->n & 1) ||
        in->hz < 34000 || in->hz > 42000)
        return false;

    const uint16_t *t = in->ticks;
    unsigned header = t[0] + t[1];
    if (t[0] < 950 || t[0] > 1300 || t[1] < 950 || t[1] > 1300 ||
        header < 2125 || header > 2375)
        return false;

    uint32_t word = 0;
    unsigned i = 2;
    unsigned elapsed = header;
    for (unsigned bit = 0; bit < 32; bit++) {
        if (i + 2 >= in->n || t[i] < 75 || t[i] > 235 || !t[i + 1])
            return false;
        unsigned span = t[i] + t[i + 1];
        i += 2;
        /* Some captures contain a brief false mark at the start of a space.
         * Merge one such pair locally. Retain its entire duration. */
        if (i + 2 < in->n && t[i - 1] <= 40 && t[i] > 0 && t[i] <= 30 && t[i + 1] > 0) {
            span += t[i] + t[i + 1];
            i += 2;
        }
        bool one = span >= 475 && span <= 645;
        if (!one && (span < 235 || span > 330))
            return false;
        word = (word << 1) | one;
        elapsed += span;
    }
    /* Bits are accumulated in chronological order. Require address 70 70
     * and the command complement. The command itself comes from the capture. */
    if ((word >> 16) != 0x7070u || ((word ^ (word >> 8)) & 255u) != 255u ||
        t[i] < 75 || t[i] > 235)
        return false;
    elapsed += t[i++];
    unsigned remaining = in->n - i;
    if (remaining && (remaining < 6 || t[i] < 5000))
        return false;

    out->hz = in->hz;
    out->ticks[0] = out->ticks[1] = leader;
    unsigned rebuilt = 2 * leader;
    for (unsigned bit = 0; bit < 32; bit++) {
        unsigned space = (word & (0x80000000u >> bit)) ? 3 * unit : unit;
        out->ticks[2 + 2 * bit] = unit;
        out->ticks[3 + 2 * bit] = space;
        rebuilt += unit + space;
    }
    out->ticks[main_edges - 1] = unit;
    rebuilt += unit;
    if (remaining) {
        /* Anchor every following short frame to its original start time. */
        unsigned next = elapsed + t[i];
        if (next <= rebuilt || next - rebuilt > UINT16_MAX)
            return false;
        out->ticks[main_edges] = next - rebuilt;
        memcpy(out->ticks + main_edges + 1, t + i + 1, (remaining - 1) * sizeof *t);
    }
    out->n = main_edges + remaining;
    return true;
}
