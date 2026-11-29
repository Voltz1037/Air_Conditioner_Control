#include "ir_Haier.h"
#include "ir_Gree.h"
#include "ir_Midea.h"
#include "ir_Coolix.h"
#include "ir_Tcl.h"
#include "ir_Kelvinator.h"
#include "ir_Daikin.h"
#include "ir_Panasonic.h"
#include "ir_Electra.h"
#include "ir_Kelon.h"
#include "catalog.h"
#include "board.h"
/* JNV and GZ055 share the 23-CB-26 header. The JNV fixed fields
   distinguish the measured JNV profile. */
static bool hualing_frame(const uint8_t *r) {
    return r[0] == 0x23 && r[1] == 0xcb && r[2] == 0x26 && r[3] == 1 && r[4] == 0 &&
           (r[5] == 0x20 || r[5] == 0x24) && (r[8] & 0xf0) == 0x10 &&
           !(r[9] | r[10] | r[11] | r[12]);
}
/* The four data-space ranges overlap under the library's common tolerance.
   Select the nearest nominal space and verify the state prefix and XOR. */
static bool receive_mi96(const Wave *wave, uint8_t *r) {
    if (wave->n < 99)
        return false;
    const auto us = [&](unsigned i) { return wave->ticks[i] * 4u; };
    if (us(0) < 780 || us(0) > 1300 || us(1) < 360 || us(1) > 770)
        return false;
    const unsigned spaces[] = {360, 838, 2182, 1444};
    for (unsigned i = 0; i < 48; i++) {
        unsigned mark = us(2 + 2 * i), space = us(3 + 2 * i);
        if (mark < 390 || mark > 790)
            return false;
        unsigned best = 0, err = ~0u;
        for (unsigned j = 0; j < 4; j++) {
            unsigned v = spaces[j];
            unsigned d = space > v ? space - v : v - space;
            if (d < err) {
                err = d;
                best = j;
            }
        }
        if (err > 120 + spaces[best] / 8)
            return false;
        if (i % 4 == 0)
            r[i / 4] = 0;
        r[i / 4] = (r[i / 4] << 2) | best;
    }
    return us(98) >= 390 && us(98) <= 790 && r[0] == 0xb6 && r[1] == 0x23 && r[2] == 0 &&
           r[3] == 0x10 && r[4] == 0x85 && r[11] == (r[5] ^ r[6] ^ r[7] ^ r[8] ^ r[9]);
}
Device decoded_state;
extern "C" int identify(const Wave *w, Wave *scratch) {
    decoded_state = {};
    if (!w->n)
        return -1;
    for (unsigned i = 0; i < w->n; i++)
        scratch->ticks[i] = w->ticks[i] > 32767 ? 65535 : w->ticks[i] * 2;
    IRrecv rx(0);
    decode_results res = {};
    res.rawbuf = scratch->ticks;
    res.rawlen = w->n;
    stdAc::state_t state{};
    int p;
    if (rx.decodeHaierAC176(&res, 0)) {
        p = 3;
        IRHaierAC176 ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    } else if (rx.decodeHaierAC160(&res, 0)) {
        p = 2;
        IRHaierAC160 ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    } else if (rx.decodeHaierACYRW02(&res, 0)) {
        p = 1;
        IRHaierACYRW02 ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    } else if (rx.decodeHaierAC(&res, 0)) {
        p = 0;
        IRHaierAC ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    } else if (rx.decodeKelvinator(&res, 0)) {
        p = 8;
        IRKelvinatorAC ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    } else if (rx.decodeGree(&res, 0)) {
        p = 4;
        IRGreeAC ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    } else if (rx.decodeMidea(&res, 0)) {
        p = 5;
        IRMideaAC ac(0);
        ac.setRaw(res.value);
        state = ac.toCommon();
    } else if (rx.decodeCOOLIX(&res, 0)) {
        p = 6;
        IRCoolixAC ac(0);
        ac.setRaw(res.value);
        state = ac.toCommon();
    } else if (rx.decodeMitsubishi112(&res, 0) && res.decode_type == TCL112AC) {
        p = hualing_frame(res.state) ? HUALING112_ID : TCL112_ID;
        IRTcl112Ac ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    }

    else if (rx.decodeKelon168(&res, 0) && res.state[0] == 0x83 && res.state[1] == 6 &&
             IRKelon168Ac::validChecksum(res.state)) {
        p = KELON168_ID;
        IRKelon168Ac ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
        state.power = res.state[18] & 0x10;
    } else if (rx.decodeKelon(&res, 0) && (res.value & 0xffff) == 0x0683) {
        p = KELON48_ID;
        IRKelonAc ac(0);
        ac.setRaw(res.value);
        state = ac.toCommon();
    } else if (rx.decodeElectraAC(&res, 0)) {
        p = AUX_ELECTRA;
        IRElectraAc ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    } else if (rx.decodeTeknopoint(&res, 0)) {
        p = hualing_frame(res.state) ? HUALING112_ID : TCL_GZ_ID;
        IRTcl112Ac ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    } else if (rx.decodeMitsubishi112(&res, 0) && res.decode_type == MITSUBISHI112 &&
               hualing_frame(res.state)) {
        p = HUALING112_ID;
        IRTcl112Ac ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    } else if (receive_mi96(w, res.state)) {
        auto r = res.state;
        if (r[0] != 0xb6 || r[1] != 0x23 || r[4] != 0x85 ||
            r[11] != (r[5] ^ r[6] ^ r[7] ^ r[8] ^ r[9]))
            return -1;
        p = MI96_ID;
        state.celsius = true;
        state.power = r[5] != 1;
        state.degrees = r[7] / 2.0f;
        state.mode = r[5] == 12   ? stdAc::opmode_t::kHeat
                     : r[5] == 10 ? stdAc::opmode_t::kDry
                     : r[5] == 11 ? stdAc::opmode_t::kFan
                                  : stdAc::opmode_t::kCool;
    } else if (rx.decodeDaikin(&res, 0)) {
        p = 9;
        IRDaikinESP ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    } else if (rx.decodeDaikin152(&res, 0)) {
        p = 10;
        IRDaikin152 ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    } else if (rx.decodePanasonicAC(&res, 0)) {
        p = 11;
        IRPanasonicAc ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    } else
        return -1;
    decoded_state.valid = 1;
    decoded_state.proto = p;
    decoded_state.on = state.power;
    decoded_state.temp = state.celsius ? state.degrees : (state.degrees - 32) * 5 / 9;
    decoded_state.mode = static_cast<int>(state.mode);
    decoded_state.sleep = state.sleep >= 0;
    decoded_state.swing = state.swingv != stdAc::swingv_t::kOff;
    return p;
}
