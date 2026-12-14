#include "../ir_edge.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
/* Stream real and synthetic envelope windows using the same offsets as TIM3. */
int main(void) {
    unsigned off, w, s;
    static uint16_t h[IR_EDGE_HISTORY];
    while (scanf("%u%u%u",&off,&s,&w)==3) {
        uint16_t rise[4];
        for(unsigned k=0;k<w+4;k++) {
            unsigned v;
            assert(scanf("%u",&v)==1 && v<=4095);
            h[(s+k-1)%IR_EDGE_HISTORY]=v;
            if(k<4)rise[k]=v;
        }
        unsigned raw=ir_ticks_from_samples(w*4);
        unsigned shift=mark_shift_ticks(h,rise,s+w,w,off);
        assert(shift<raw);
        printf("%u\n",4*(raw-shift));
    }
    return 0;
}
