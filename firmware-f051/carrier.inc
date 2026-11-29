#include "app.h"
IRsend::IRsend(uint16_t pin, bool, bool) : IRpin(pin) {}
void IRsend::begin() {}
void IRsend::enableIROut(uint32_t freq, uint8_t) { ir_carrier(freq < 1000 ? freq * 1000 : freq); }
uint16_t IRsend::mark(uint16_t usec) {
    ir_pulse(1, usec);
    return 0;
}
void IRsend::space(uint32_t usec) { ir_pulse(0, usec); }
IRtimer::IRtimer() { reset(); }
void IRtimer::reset() { start = micros(); }
uint32_t IRtimer::elapsed() { return micros() - start; }
