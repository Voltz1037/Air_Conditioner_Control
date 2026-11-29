#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum {
    POWER = 1,
    TEMP_MINUS = 0,
    TEMP_PLUS = 2,
    MODE = 3,
    FAN = 4,
    SWING = 5,
    SLEEP = 6,
    TIMER = 7,
    SCENE = 8,
    MENU = 9,
    OK = 10,
    LEARN = 11
};
enum { TURBO = 1, QUIET = 2, LIGHT = 4, ECO = 8, HEALTH = 16, CLEAN = 32, HSWING = 64 };
typedef struct {
    uint8_t valid, proto, on, temp, mode, fan, swing, sleep, extras, ac_timer_on;
    uint16_t ac_timer_minutes;
} Device;
void send_device(Device d, Device old);
void ir_carrier(unsigned hz);
void ir_pulse(unsigned active, unsigned us);
uint32_t micros(void);
#ifdef __cplusplus
}
#endif
