#include "../board.h"
#include "../store.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char mem[1 << 20], backup[8192];
static int budget = -1;
static int available(void) {
    if (budget < 0)
        return 1;
    if (!budget)
        return 0;
    budget--;
    return 1;
}
unsigned nor_id(void) { return 0xc84014; }
void nor_read(unsigned a, void *d, unsigned n) {
    assert(a + n <= sizeof mem);
    memcpy(d, mem + a, n);
}
bool nor_write(unsigned a, const void *s, unsigned n) {
    const uint8_t *p = s;
    while (n--) {
        if (!available())
            return false;
        mem[a++] &= *p++;
    }
    return true;
}
bool nor_erase(unsigned a) {
    for (unsigned i = 0; i < 4096; i++) {
        if (!available())
            return false;
        mem[a + i] = 255;
    }
    return true;
}
int main(void) {
    memset(mem, 255, sizeof mem);
    assert(store_init());
    Wave a = {.n = 1023, .hz = 38000}, b = a, r = {0};
    a.ticks[0] = 100;
    b.ticks[0] = 200;
    for (unsigned i = 0; i < 64; i++) {
        a.ticks[1] = i;
        assert(scene_save(i, 17, &a));
    }
    for (unsigned i = 0; i < 64; i++) {
        assert(scene_read(i, 17, &r) && r.n == 1023 && r.ticks[1] == i);
        assert(!scene_read(i, 23, &r));
    }
    bool generic = false;
    assert(scene_read_mode(0,17,&r,&generic) && generic);
    /* SW1 sector: no format tag. Legacy data and header CRC unchanged. */
    memset(mem + 8192 + 4092, 255, 4);
    assert(scene_read_mode(0,17,&r,&generic) && !generic);
    memcpy(backup, mem + 8192, 8192);
    unsigned cuts = 0;
    for (int i = 0; i <= 6184; i++) {
        memcpy(mem + 8192, backup, 8192);
        budget = i;
        bool ok = scene_save(0, 17, &b);
        assert(scene_read_mode(0,17,&r,&generic) && generic == ok);
        assert(r.ticks[0] == (ok ? 200 : 100));
        cuts++;
    }
    assert(generic);
    budget = -1;
    assert(scene_delete(0, 17));
    assert(!scene_read(0, 17, &r));
    assert(scene_read(1, 17, &r));
    printf("64 full slots, %u interrupted update positions and delete isolation passed\n", cuts);
    return 0;
}
