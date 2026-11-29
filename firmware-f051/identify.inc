#include "ir_Haier.h"
#include "ir_Gree.h"
#include "ir_Midea.h"
#include "ir_Coolix.h"
#include "ir_Tcl.h"
#include "ir_Kelvinator.h"
#include "ir_Daikin.h"
#include "ir_Panasonic.h"
#include "board.h"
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
        p = 7;
        IRTcl112Ac ac(0);
        ac.setRaw(res.state);
        state = ac.toCommon();
    }

    else if (rx.decodeDaikin(&res, 0)) {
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
