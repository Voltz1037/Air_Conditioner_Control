#pragma once
#include "board.h"
typedef struct {
    uint8_t current, timer_pending;
    uint16_t identity[4], next_identity;
    Device dev[4];
    uint8_t backlight_enabled;
} Config;
bool store_init(void);
bool config_load(Config *c);
bool config_save(const Config *c);
bool scene_read_mode(unsigned slot, unsigned owner, Wave *w, bool *generic);
bool scene_read(unsigned slot, unsigned owner, Wave *w);
bool scene_save(unsigned slot, unsigned owner, const Wave *w);
bool scene_delete(unsigned slot, unsigned owner);
unsigned scene_owner(unsigned slot);
