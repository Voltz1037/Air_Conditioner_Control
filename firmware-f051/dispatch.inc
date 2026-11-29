#include "app.h"
extern "C" void send_device(Device d, Device prev) {
    const bool on = d.on;
    native_minutes = d.ac_timer_minutes;
    native_on = d.ac_timer_on;
    haier_command = on ? kHaierAcCmdOn : kHaierAcCmdOff;
    haier_button = kHaierAcYrw02ButtonPower;
    if (on == prev.on) {
        if (d.temp != prev.temp) {
            bool up = d.temp > prev.temp;
            haier_command = up ? kHaierAcCmdTempUp : kHaierAcCmdTempDown;
            haier_button = up ? kHaierAcYrw02ButtonTempUp : kHaierAcYrw02ButtonTempDown;
        } else if (d.mode != prev.mode) {
            haier_command = kHaierAcCmdMode;
            haier_button = kHaierAcYrw02ButtonMode;
        } else if (d.fan != prev.fan) {
            haier_command = kHaierAcCmdFan;
            haier_button = kHaierAcYrw02ButtonFan;
        } else if (d.swing != prev.swing) {
            haier_command = kHaierAcCmdSwing;
            haier_button = kHaierAcYrw02ButtonSwingV;
        } else if (d.sleep != prev.sleep) {
            haier_command = kHaierAcCmdSleep;
            haier_button = kHaierAcYrw02ButtonSleep;
        } else if ((d.extras ^ prev.extras) & HEALTH) {
            haier_command = kHaierAcCmdHealth;
            haier_button = kHaierAcYrw02ButtonHealth;
        } else if ((d.extras ^ prev.extras) & HSWING)
            haier_button = kHaierAcYrw02ButtonSwingH;
        else if ((d.extras ^ prev.extras) & LIGHT)
            haier_button = kHaierAc160ButtonLight;
        else if ((d.extras ^ prev.extras) & CLEAN)
            haier_button = kHaierAc160ButtonClean;
        else if (d.extras != prev.extras)
            haier_button = kHaierAcYrw02ButtonTurbo;
    }
    const auto m = static_cast<stdAc::opmode_t>(d.mode);
    const stdAc::fanspeed_t speeds[] = {stdAc::fanspeed_t::kAuto, stdAc::fanspeed_t::kLow,
                                        stdAc::fanspeed_t::kMedium, stdAc::fanspeed_t::kHigh};
    const auto f = speeds[d.fan];
    bool toggle = d.proto == 5 || d.proto == 6;
    const stdAc::swingv_t positions[] = {stdAc::swingv_t::kOff, stdAc::swingv_t::kAuto,
                                         stdAc::swingv_t::kHighest, stdAc::swingv_t::kMiddle,
                                         stdAc::swingv_t::kLowest};
    const auto v = positions[toggle ? (d.swing != prev.swing) : d.swing];
    const auto h = (d.extras & HSWING) ? stdAc::swingh_t::kAuto : stdAc::swingh_t::kOff;
    unsigned bits = d.extras;
    bool q = bits & QUIET, t = bits & TURBO, l = bits & LIGHT, e = bits & ECO, b = bits & HEALTH,
         c = bits & CLEAN;
    int s = d.sleep ? 0 : -1;
    switch (d.proto) {
    case 0: {
        IRHaierAC a(0);
        haier(&a, on, m, d.temp, f, v, b, s, -1);
        break;
    }
    case 1: {
        IRHaierACYRW02 a(0);
        haierYrwo2(&a, on, m, true, d.temp, f, v, h, t, q, b, s);
        break;
    }
    case 2: {
        IRHaierAC160 a(0);
        haier160(&a, on, m, true, d.temp, f, v, t, q, b, c, l, prev.extras & LIGHT, s);
        break;
    }
    case 3: {
        IRHaierAC176 a(0);
        haier176(&a, V9014557_A, on, m, true, d.temp, f, v, h, t, q, b, s);
        break;
    }
    case 4: {
        IRGreeAC a(0);
        gree(&a, YAW1F, on, m, true, d.temp, f, v, h, false, t, e, l, c, s);
        break;
    }
    case 5: {
        IRMideaAC a(0);
        unsigned change = bits ^ prev.extras;
        midea(&a, on, m, true, d.temp, kNoTempValue, f, v, false, q, prev.extras & QUIET,
              change & TURBO, change & ECO, change & LIGHT, change & CLEAN, s);
        break;
    }
    case 6: {
        IRCoolixAC a(0);
        unsigned change = bits ^ prev.extras;
        coolix(&a, on, m, d.temp, kNoTempValue, f, v, h, false, change & TURBO, change & LIGHT,
               change & CLEAN, d.sleep != prev.sleep ? 0 : -1);
        break;
    }
    case 7: {
        IRTcl112Ac a(0);
        tcl112(&a, TAC09CHSD, on, m, d.temp, f, v, h, q, t, l, e, b);
        break;
    }
    case 8: {
        IRKelvinatorAC a(0);
        kelvinator(&a, on, m, d.temp, f, v, h, q, t, l, b, c);
        break;
    }
    case 9: {
        IRDaikinESP a(0);
        daikin(&a, on, m, d.temp, f, v, h, q, t, e, c);
        break;
    }
    case 10: {
        IRDaikin152 a(0);
        daikin152(&a, on, m, d.temp, f, v, q, t, e);
        break;
    }
    case 11: {
        IRPanasonicAc a(0);
        panasonic(&a, kPanasonicRkr, on, m, d.temp, f, v, h, q, t, b, -1);
        break;
    }
    }
}
