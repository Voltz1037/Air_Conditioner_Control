#include "app.h"
#include "catalog.h"
#include "recorded.inc"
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
    case HAIER176_B:
    case 3: {
        IRHaierAC176 a(0);
        haier176(&a, d.proto == HAIER176_B ? V9014557_B : V9014557_A, on, m, true, d.temp, f, v, h,
                 t, q, b, s);
        break;
    }
    case GREE_YBOFB:
    case GREE_YX1FSF:
    case 4: {
        IRGreeAC a(0);
        gree(&a,
             d.proto == GREE_YBOFB    ? YBOFB
             : d.proto == GREE_YX1FSF ? YX1FSF
                                      : YAW1F,
             on, m, true, d.temp, f, v, h, false, t, e, l, c, s);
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
    case AUX_ELECTRA: {
        IRElectraAc a(0);
        electra(&a, on, m, d.temp, kNoTempValue, f, v, h, false, q, t, (bits ^ prev.extras) & LIGHT,
                c);
        break;
    }
    case KELON48_ID: {
        IRKelonAc a(0);
        kelon(&a, on != prev.on, m, 0, d.temp, f, d.swing != prev.swing, t, s);
        break;
    }
    case KELON168_ID: {
        IRKelon168Ac a(0);
        a.setModel(DG11R201);
        a.setPower(on);
        a.setMode(a.convertMode(m));
        a.setTemp(d.temp);
        a.setFan(a.convertFan(f));
        a.setSwing(d.swing);
        a.setSleep(d.sleep);
        a.setLight(l);
        a.setSuper(t);
        unsigned cmd = kKelon168CommandPower;
        if (on == prev.on) {
            if (d.temp != prev.temp)
                cmd = kKelon168CommandTemp;
            else if (d.mode != prev.mode)
                cmd = kKelon168CommandMode;
            else if (d.fan != prev.fan)
                cmd = kKelon168CommandFanSpeed;
            else if (d.swing != prev.swing)
                cmd = kKelon168CommandSwing;
            else if (d.sleep != prev.sleep)
                cmd = kKelon168CommandSleep;
            else if ((bits ^ prev.extras) & LIGHT)
                cmd = kKelon168CommandLight;
            else if ((bits ^ prev.extras) & TURBO)
                cmd = kKelon168CommandSuper;
        }
        a.setCommand(cmd);
        auto raw = a.getRaw(false);
        if (on == prev.on)
            raw[2] &= ~4u; // bit 2 is a power-button event
        a.send();
        break;
    }
    case MI96_ID:
        send_mi96(d);
        break;
    case HUALING112_ID:
        send_hualing(d);
        break;
    case TCL_GZ_ID: {
        IRTcl112Ac a(0);
        a.setModel(GZ055BE1);
        a.setPower(on);
        a.setMode(a.convertMode(m));
        a.setTemp(d.temp);
        a.setFan(a.convertFan(f));
        a.setSwingVertical(a.convertSwingV(v));
        a.setSwingHorizontal(h != stdAc::swingh_t::kOff);
        a.setTurbo(t);
        a.setLight(l);
        a.setEcono(e);
        a.setHealth(b);
        IRsend sender(0);
        sender.sendTeknopoint(a.getRaw());
        break;
    }
    case 11: {
        IRPanasonicAc a(0);
        panasonic(&a, kPanasonicRkr, on, m, d.temp, f, v, h, q, t, b, -1);
        break;
    }
    }
}
