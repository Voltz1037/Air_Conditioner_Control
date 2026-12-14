#pragma once
#include "app.h"
#include <stdbool.h>
#define MAX_EDGES 1023
#define SLOTS 64
typedef struct {
    uint16_t n, hz;
    uint16_t ticks[MAX_EDGES];
} Wave; /* 4 us units */

enum { IR_TRACE_WINDOWS = 192, IR_WINDOW_SAMPLES = 4, IR_SAMPLE_NS = 6625 };
typedef struct {
    uint16_t low, high;
    bool was_mark, edge_confirmed;
} IrTraceWindow;
typedef struct {
    unsigned first_sample, count, mark_threshold, space_threshold;
    unsigned adjusted_marks, max_shift_ticks;
    IrTraceWindow windows[IR_TRACE_WINDOWS];
} IrTrace;

void board_init(void);
unsigned keys(void);
int key_event(void);
bool key_busy(void);
void key_set_sleep(bool asleep);
bool key_wake_requested(void);
void uart(const char *s);
int uart_get(void);
void panel_on(void);
void panel_off(void);
void backlight(bool on);
void lcd_page(unsigned page, const uint8_t *pixels);
void idle_stop(void);
void idle_tick(void);
void tx_end(void);
int capture(Wave *w, IrTrace *trace);
void replay(const Wave *w);
void nor_read(unsigned addr, void *dst, unsigned len);
bool nor_write(unsigned addr, const void *src, unsigned len);
bool nor_erase(unsigned addr);
unsigned nor_id(void);
