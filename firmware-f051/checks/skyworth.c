#include "../skyworth_replay.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static unsigned sum_ticks(const Wave *w, unsigned count) {
    unsigned t = 0;
    for (unsigned i = 0; i < count; i++) t += w->ticks[i];
    return t;
}

/* The expected value below is a test assertion only. Production code extracts
 * the command byte from the measured symbol periods. */
static unsigned cases, rejected;
static void check(Wave *input, unsigned slot) {
    Wave before = *input, out = {0};
    assert(skyworth_timed_copy(input, &out));
    assert(!memcmp(&before, input, sizeof before));
    assert(out.hz == input->hz);
    assert(out.ticks[0] == 1125 && out.ticks[1] == 1125 && out.ticks[66] == 140);
    uint32_t bits = 0;
    for (unsigned i = 0; i < 32; i++) {
        assert(out.ticks[2 + 2*i] == 140);
        uint16_t off = out.ticks[3 + 2*i];
        assert(off == 140 || off == 420);
        bits = (bits << 1) | (off == 420);
    }
    assert(bits == 0x707030cfu);
    unsigned gap = 1;
    while (gap < input->n && input->ticks[gap] < 5000) gap += 2;
    assert(gap < input->n && input->n - gap == out.n - 67u);
    assert(sum_ticks(input, gap + 1) == sum_ticks(&out, 68));
    assert(!memcmp(input->ticks + gap + 1, out.ticks + 68,
                   (input->n - gap - 1) * sizeof(uint16_t)));
    printf("slot=%02u segments=%u -> %u word=%08X hz=%u repeat_start_us=%u repeats_preserved=yes\n",
           slot,input->n,out.n,bits,out.hz,4*sum_ticks(&out,68));
    cases++;
    Wave copy=out, tmp={0};
    copy.n=67;
    assert(skyworth_timed_copy(&copy,&tmp) && tmp.n==67);
    for (unsigned command=0;command<256;command++) {
        for (unsigned bit=0;bit<8;bit++) {
            bool v=(command>>(7-bit))&1;
            copy.ticks[35+2*bit]=v?420:140;
            copy.ticks[51+2*bit]=v?140:420;
        }
        assert(skyworth_timed_copy(&copy,&tmp) && !memcmp(copy.ticks,tmp.ticks,67*sizeof(uint16_t)));
    }
    for (unsigned bit=0;bit<32;bit++) {
        copy=out;
        copy.ticks[3+bit*2]=560-copy.ticks[3+bit*2];
        assert(!skyworth_timed_copy(&copy,&tmp));
        rejected++;
    }
    copy=out;copy.ticks[0]=2250;assert(!skyworth_timed_copy(&copy,&tmp));
    copy=out;copy.n=65;assert(!skyworth_timed_copy(&copy,&tmp));
    copy=out;copy.ticks[67]=100;assert(!skyworth_timed_copy(&copy,&tmp));
    copy=out;copy.hz=56000;assert(!skyworth_timed_copy(&copy,&tmp));
    copy=out;copy.ticks[3]=260;assert(!skyworth_timed_copy(&copy,&tmp));
    rejected+=5;
}
int main(void) {
    char line[640];
    Wave wave={0};
    unsigned slot=0,owner,hz,n,used=0,first;
    while(fgets(line,sizeof line,stdin)){
        unsigned next;
        if (sscanf(line,"IRSCENE slot=%u result=ok owner=%u hz=%u segments=%u",
                   &next,&owner,&hz,&n)==4){
            if(slot){assert(used==wave.n);check(&wave,slot);}
            assert(n<=MAX_EDGES);
            used=0;slot=next;wave.hz=hz;wave.n=n;
        } else if(sscanf(line,"IRWAVE slot=%u first=%u",&next,&first)==2){
            assert(slot==next && first==used+1);
            char *p=strstr(line,"ticks=");assert(p);p+=6;
            do{
                char *end;
                unsigned val=strtoul(p,&end,10);
                assert(end!=p&&val<=65535&&used<MAX_EDGES);
                wave.ticks[used++]=val;
                if(*end!=',')break;
                p=end+1;
            }while(1);
        }
    }
    assert(slot&&used==wave.n);check(&wave,slot);
    assert(cases==7);
    printf("captures=%u/7; rejected_bad_inputs=%u; all 256 complementary command pairs preserved\n",cases,rejected);
    return 0;
}
