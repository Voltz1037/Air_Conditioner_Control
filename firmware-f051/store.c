#include "store.h"
#include <string.h>
#include <stddef.h>
/* Each logical record has two 4 KiB sectors. The valid marker is programmed last. */
typedef struct {
    uint32_t magic, seq, crc;
    uint16_t len, owner;
    uint32_t valid;
} Header;
#define MAGIC 0x41435231u
#define COMMIT 0x35ac97e1u
static bool online;
static unsigned sector(unsigned index, unsigned copy) { return (index * 2 + copy) * 4096; }
static uint32_t crc(uint32_t c, const void *data, unsigned size) {
    const uint8_t *p = data;
    while (size--) {
        c ^= *p++;
        for (unsigned b = 0; b < 8; b++)
            c = (c >> 1) ^ ((0u - (c & 1)) & 0xedb88320u);
    }
    return c;
}
static unsigned checksum(unsigned a, Header h) {
    uint8_t tmp[64];
    unsigned v = crc(crc(~0u, &h.seq, 4), &h.len, 4);
    for (unsigned i = 0; i < h.len; i += sizeof tmp) {
        unsigned n = h.len - i;
        if (n > sizeof tmp)
            n = sizeof tmp;
        nor_read(a + sizeof h + i, tmp, n);
        v = crc(v, tmp, n);
    }
    return ~v;
}
static bool header(unsigned addr, Header *h) {
    nor_read(addr, h, sizeof *h);
    return h->magic == MAGIC && h->valid == COMMIT && h->len <= sizeof(Wave) &&
           checksum(addr, *h) == h->crc;
}
static int latest(unsigned id, Header *h) {
    if (!online || id > SLOTS)
        return -1;
    Header a, b;
    bool av = header(sector(id, 0), &a), bv = header(sector(id, 1), &b);
    if (!av && !bv)
        return -1;
    if (bv && (!av || (int32_t)(b.seq - a.seq) > 0)) {
        *h = b;
        return 1;
    }
    *h = a;
    return 0;
}
static bool write_record(unsigned id, unsigned owner, const void *p, unsigned n) {
    if (!online || id > SLOTS || n > sizeof(Wave))
        return false;
    Header old = {0};
    int current = latest(id, &old);
    unsigned a = sector(id, current == 0);
    Header h = {MAGIC, old.seq + 1, 0, n, owner, 0xffffffff};
    h.crc = ~crc(crc(crc(~0u, &h.seq, 4), &h.len, 4), p, n);
    if (!nor_erase(a) || !nor_write(a, &h, sizeof h) || (n && !nor_write(a + sizeof h, p, n)) ||
        checksum(a, h) != h.crc)
        return false;
    uint32_t commit = COMMIT;
    return nor_write(a + offsetof(Header, valid), &commit, 4) && header(a, &old);
}
bool store_init(void) {
    online = nor_id() == 0xc84014;
    return online;
}
bool config_save(const Config *c) { return write_record(0, 0, c, sizeof *c); }
bool config_load(Config *c) {
    Header h;
    int k = latest(0, &h);
    /* The original configuration ends just before the backlight preference. */
    if (k < 0 || (h.len != sizeof *c && h.len != offsetof(Config, backlight_enabled)))
        return false;
    memset(c, 0, sizeof *c);
    nor_read(sector(0, k) + sizeof h, c, h.len);
    return c->current < 4;
}
unsigned scene_owner(unsigned s) {
    Header h;
    return s < SLOTS && latest(s + 1, &h) >= 0 && h.len ? h.owner : 0;
}
bool scene_read(unsigned s, unsigned owner, Wave *w) {
    Header h;
    if (s >= SLOTS)
        return false;
    int k = latest(s + 1, &h);
    if (k < 0 || h.owner != owner || h.len < 6)
        return false;
    nor_read(sector(s + 1, k) + sizeof h, w, h.len);
    return w->n <= MAX_EDGES && (w->n & 1) && h.len == 4 + 2 * w->n && w->hz >= 28000 &&
           w->hz <= 60000;
}
bool scene_save(unsigned s, unsigned owner, const Wave *w) {
    return s < SLOTS && owner && w->n && w->n <= MAX_EDGES &&
           write_record(s + 1, owner, w, 4 + 2 * w->n);
}
bool scene_delete(unsigned s, unsigned owner) {
    return s < SLOTS && scene_owner(s) == owner && write_record(s + 1, 0, 0, 0);
}
