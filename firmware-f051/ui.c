#include "store.h"
#include <string.h>
#include <stdio.h>
#include "glyphs.h"
enum Page {
    HOME,
    MAIN,
    DEVICES,
    BRANDS,
    OPTIONS,
    SCENES,
    RECORD,
    REPEAT,
    TRY,
    CONFIRM_SAVE,
    DELETE_SCENE,
    DELETE_DEVICE,
    TIMERS
};
extern Device decoded_state;
extern int identify(const Wave *, Wave *);
static int recognized = -1;
static enum Page page;
static Config cfg;
static Wave wave, second;
static unsigned index_, slot, target, option, timer_choice, owner_device;
static uint32_t timer_left, light_from, last_action;
static bool timer_on, lit, powered, debug, dirty;
static const char *notice;
static unsigned notice_at;
static const char *brands[] = {"海尔 AC",    "海尔 YRW02", "海尔 160",    "海尔 176",
                               "格力 YAW1F", "美的 48",    "酷冷 COOLIX", "TCL 112",
                               "Kelvinator", "大金 280",   "大金 152",    "松下 RKR"};
static const char *rooms[] = {"卧室", "客厅", "书房", "客房"};
static const char *modes[] = {"自动", "制冷", "制热", "除湿", "送风"};
static const char *fans[] = {"自动", "低", "中", "高"};
static const char *angles[] = {"关", "自动", "上", "中", "下"};
static bool native_timer;
static const unsigned native_steps[] = {0, 1, 2, 3, 4, 6, 8, 12};
static unsigned timer_mins(void) {
    return native_steps[timer_choice] * (cfg.dev[cfg.current].proto == 4 ? 30 : 20);
}
static const char *opts[] = {"强劲", "静音", "灯光", "节能", "健康", "清洁", "左右摆风"};
static const uint8_t capabilities[] = {16, 83, 55, 83, 109, 47, 37, 95, 119, 107, 11, 83};
static const unsigned minutes[] = {0, 1, 5, 10, 30, 60, 120, 240};
static const char *menus[] = {"设备档案", "匹配协议", "附加功能", "删除档案", "删除场景"};
static Device *device(void) { return &cfg.dev[cfg.current]; }
static void message(const char *s) {
    notice = s;
    notice_at = micros();
    dirty = true;
    uart(s);
    uart("\r\n");
}
static bool persist(void) {
    if (config_save(&cfg))
        return true;
    message("保存失败");
    return false;
}
static void transmit(Device d, Device old) {
    send_device(d, old);
    tx_end();
    message("已发射");
}
static void go(enum Page p) {
    page = p;
    index_ = 0;
    notice = 0;
    dirty = true;
}
static void activate(void) {
    if (!powered) {
        panel_on();
        powered = true;
        dirty = true;
    }
    last_action = micros();
}
static void label(char *b, unsigned size, const char *fmt, const char *a, unsigned n) {
    snprintf(b, size, fmt, a, n);
}
static void line(unsigned row, const char *s) {
    uint8_t top[128] = {0}, bot[128] = {0};
    unsigned x = 0;
    while (*s) {
        uint32_t cp = (uint8_t)*s++;
        if (cp >= 0xe0) {
            cp = ((cp & 15) << 12) | (((uint8_t)*s++ & 63) << 6);
            cp |= (uint8_t)*s++ & 63;
        }
        unsigned w = cp < 128 ? 7 : 13;
        if (x + w > 128)
            break;
        unsigned lo = 0, hi = GLYPHS;
        while (lo < hi) {
            unsigned k = (lo + hi) / 2;
            if (glyph[k].code < cp)
                lo = k + 1;
            else
                hi = k;
        }
        if (lo < GLYPHS && glyph[lo].code == cp) {
            for (unsigned i = 0; i < w; i++) {
                top[x + i] = glyph[lo].data[i];
                bot[x + i] = glyph[lo].data[13 + i];
            }
        }
        x += w;
    }
    lcd_page(row * 2, top);
    lcd_page(row * 2 + 1, bot);
}
static void draw(void) {
    char a[64] = {0}, b[64] = {0}, c[64] = {0};
    const char *d = "温度选 确认 返回";
    Device v = *device();
    unsigned own;
    switch (page) {
    case HOME:
        snprintf(a, sizeof a, "%s %s", rooms[cfg.current], brands[v.proto]);
        snprintf(b, sizeof b, "%s %u C %s", v.on ? "开机" : "关机", v.temp, modes[v.mode]);
        snprintf(c, sizeof c, "风速%s 摆风%s", fans[v.fan], angles[v.swing]);
        d = v.sleep ? "睡眠开" : "菜单设置 学习录入";
        if (v.ac_timer_minutes)
            snprintf(c, sizeof c, "空调定时%u分", v.ac_timer_minutes);
        if (timer_left)
            snprintf(c, sizeof c, "定时%s %u分", timer_on ? "开" : "关",
                     (timer_left + 59999) / 60000);
        break;
    case MAIN:
        strcpy(a, "菜单");
        strcpy(b, menus[index_]);
        break;
    case DEVICES:
        strcpy(a, "设备档案");
        strcpy(b, rooms[target]);
        strcpy(c, cfg.dev[target].valid ? brands[cfg.dev[target].proto] : "空档案");
        break;
    case BRANDS:
        strcpy(a, "匹配协议");
        strcpy(b, brands[index_]);
        strcpy(c, "电源试发 确认保存");
        break;
    case OPTIONS:
        strcpy(a, "附加功能");
        strcpy(b, opts[option]);
        strcpy(c, (v.extras & (1u << option)) ? "当前开" : "当前关");
        break;
    case SCENES:
    case RECORD:
    case DELETE_SCENE:
        label(a, sizeof a, "%s %02u",
              page == RECORD         ? "学习槽"
              : page == DELETE_SCENE ? "删除槽"
                                     : "场景",
              slot + 1);
        own = scene_owner(slot);
        strcpy(b, own == cfg.identity[cfg.current] && own ? "本设备已存"
                  : own                                   ? "其他档案已存"
                                                          : "空槽");
        strcpy(c, page == RECORD ? "确认开始学习" : page == SCENES ? "确认回放" : "确认选择");
        break;
    case REPEAT:
        strcpy(a, "第二次学习");
        strcpy(b, "确认后再发同一指令");
        break;
    case TRY:
        strcpy(a, recognized >= 0 ? brands[recognized] : "原始波形");
        snprintf(b, sizeof b, "%u Hz  %u段", wave.hz, wave.n);
        if (recognized >= 0)
            snprintf(c, sizeof c, "%s %u C 确认试发", decoded_state.on ? "开" : "关",
                     decoded_state.temp);
        else
            strcpy(c, "对准空调 确认试发");
        break;
    case CONFIRM_SAVE:
        strcpy(a, "确认保存场景");
        strcpy(b, "将替换所选槽");
        break;
    case DELETE_DEVICE:
        strcpy(a, "确认删除设备");
        strcpy(b, rooms[cfg.current]);
        break;
    case TIMERS:
        strcpy(a, timer_on ? "定时开机" : "定时关机");
        snprintf(b, sizeof b, "%u 分钟", native_timer ? timer_mins() : minutes[timer_choice]);
        strcpy(c, native_timer ? "空调执行 模式切换" : "本机执行 保持对准");
        d = "电源换方向 确认";
        break;
    }
    line(0, a);
    line(1, b);
    line(2, c);
    line(3, notice ? notice : d);
    dirty = false;
}
static Device factory(unsigned protocol) {
    Device v = {.valid = 1, .proto = protocol, .temp = 26, .mode = 1};
    return v;
}
static unsigned cycle(unsigned x, int delta, unsigned n) { return (x + n + delta) % n; }
static unsigned nextopt(unsigned p, unsigned from, int step) {
    do {
        from = cycle(from, step, 7);
    } while (!(capabilities[p] & (1u << from)));
    return from;
}
static bool comparable(const Wave *a, const Wave *b) {
    if (a->n != b->n || a->hz + 1800 < b->hz || b->hz + 1800 < a->hz)
        return false;
    for (unsigned i = 0; i < a->n; i++) {
        unsigned x = a->ticks[i], y = b->ticks[i], diff = x > y ? x - y : y - x;
        if (diff > 18 + (x + y) / 9)
            return false;
    }
    return true;
}
static void learn(bool verify) {
    line(0, verify ? "再发同一状态" : "请发原遥控指令");
    line(1, "原遥控对准灯头");
    line(2, "等待十五秒");
    line(3, "");
    int r = capture(verify ? &second : &wave);
    last_action = micros();
    dirty = true;
    if (r) {
        message(r == -6   ? "未收到 请重试"
                : r == -2 ? "信号溢出"
                : r == -4 ? "环境过亮"
                          : "波形无效");
        return;
    }
    if (verify && !comparable(&wave, &second)) {
        go(RECORD);
        message("两次不同 请重学");
        return;
    }
    if (verify)
        recognized = identify(&wave, &second);
    go(verify ? TRY : REPEAT);
}
static void brand_save(void) {
    bool fresh = !cfg.dev[target].valid || cfg.dev[target].proto != index_;
    if (fresh) {
        if (timer_left && owner_device == target) {
            timer_left = 0;
            cfg.timer_pending = 0;
        }
        cfg.dev[target] = factory(index_);
        cfg.identity[target] = ++cfg.next_identity;
    }
    cfg.current = target;
    if (!persist())
        return;
    go(HOME);
    message("档案已保存");
}
static bool confirm_delete;
static void key(unsigned k, bool held) {
    activate();
    dirty = true;
    notice = 0;
    Device *d = device(), old = *d;
    int step = k == TEMP_MINUS ? -1 : k == TEMP_PLUS ? 1 : 0;
    if (held && k == OK) {
        backlight(true);
        lit = true;
        light_from = micros();
        return;
    }
    if (k == LEARN && page != HOME) {
        go(HOME);
        confirm_delete = false;
        return;
    }
    switch (page) {
    case HOME:
        if (k == MENU) {
            go(MAIN);
            return;
        }
        if (k == SCENE || k == LEARN) {
            go(k == SCENE ? SCENES : RECORD);
            return;
        }
        if (k == TIMER) {
            timer_on = !d->on;
            native_timer = d->proto == 4 || d->proto == 7;
            go(TIMERS);
            return;
        }
        if (k == OK) {
            message("设置已保存");
            return;
        }
        if (k == POWER)
            d->on = !d->on;
        else if (step) {
            unsigned low = (d->proto == 5 || d->proto == 6) ? 17 : 16,
                     high = d->proto == 7 ? 31 : 30;
            if (d->temp + step < (int)low || d->temp + step > (int)high) {
                message("温度已到边界");
                return;
            }
            d->temp += step;
            d->on = 1;
        } else if (k == MODE) {
            d->mode = (d->mode + 1) % 5;
            d->on = 1;
        } else if (k == FAN) {
            d->fan = (d->fan + 1) % 4;
            d->on = 1;
        } else if (k == SWING) {
            d->swing = (d->swing + 1) % ((d->proto < 5 || d->proto == 7 || d->proto == 11) ? 5 : 2);
            d->on = 1;
        } else if (k == SLEEP) {
            if (d->proto >= 7) {
                message("此协议无睡眠");
                return;
            }
            d->sleep ^= 1;
            d->on = 1;
        } else
            return;
        transmit(*d, old);
        persist();
        break;
    case MAIN:
        if (step) {
            index_ = cycle(index_, step, 5);
            break;
        }
        if (k != OK)
            break;
        target = cfg.current;
        switch (index_) {
        case 0:
            go(DEVICES);
            break;
        case 1:
            go(BRANDS);
            index_ = d->proto;
            break;
        case 2:
            go(OPTIONS);
            option = nextopt(d->proto, 6, 1);
            break;
        case 3:
            go(DELETE_DEVICE);
            break;
        case 4:
            go(DELETE_SCENE);
            confirm_delete = false;
            break;
        }
        break;
    case DEVICES:
        if (step)
            target = cycle(target, step, 4);
        if (k == OK) {
            if (cfg.dev[target].valid) {
                cfg.current = target;
                go(HOME);
                persist();
            } else
                go(BRANDS);
        }
        break;
    case BRANDS:
        if (step)
            index_ = cycle(index_, step, 12);
        if (k == POWER) {
            Device test = factory(index_);
            test.on = 1;
            transmit(test, factory(index_));
        }
        if (k == OK)
            brand_save();
        break;
    case OPTIONS:
        if (step)
            option = nextopt(d->proto, option, step);
        if (k == OK) {
            d->extras ^= 1u << option;
            d->on = 1;
            transmit(*d, old);
            persist();
        }
        break;
    case SCENES:
    case RECORD:
    case DELETE_SCENE:
        if (step) {
            slot = cycle(slot, step * (held ? 8 : 1), SLOTS);
            confirm_delete = false;
            break;
        }
        if (k != OK)
            break;
        if (page == RECORD) {
            learn(false);
            break;
        }
        if (page == DELETE_SCENE) {
            if (!confirm_delete) {
                confirm_delete = true;
                message("再按确认删除");
            } else {
                bool ok = scene_delete(slot, cfg.identity[cfg.current]);
                confirm_delete = false;
                message(ok ? "场景已删除" : "无本设备场景");
            }
            break;
        }
        if (scene_read(slot, cfg.identity[cfg.current], &wave)) {
            replay(&wave);
            message("场景已发射");
        } else
            message("无本设备场景");
        break;
    case REPEAT:
        if (k == OK)
            learn(true);
        break;
    case TRY:
        if (k == OK) {
            replay(&wave);
            go(CONFIRM_SAVE);
            message("空调响应后确认");
        }
        break;
    case CONFIRM_SAVE:
        if (k == OK) {
            if (scene_save(slot, cfg.identity[cfg.current], &wave)) {
                go(HOME);
                message("场景已保存");
            } else
                message("保存失败");
        }
        break;
    case DELETE_DEVICE:
        if (k == OK) {
            unsigned next = 4;
            for (unsigned i = 0; i < 4; i++)
                if (i != cfg.current && cfg.dev[i].valid) {
                    next = i;
                    break;
                }
            if (next == 4) {
                message("保留最后档案");
                break;
            }
            if (owner_device == cfg.current) {
                timer_left = 0;
                cfg.timer_pending = 0;
            }
            d->valid = 0;
            cfg.current = next;
            go(HOME);
            persist();
        }
        break;
    case TIMERS:
        if (step)
            timer_choice = cycle(timer_choice, step, 8);
        if (k == POWER)
            timer_on = !timer_on;
        if (k == MODE && (d->proto == 4 || d->proto == 7))
            native_timer = !native_timer;
        if (k == OK && native_timer) {
            d->ac_timer_minutes = timer_mins();
            d->ac_timer_on = timer_on;
            if (d->proto == 4 && d->ac_timer_minutes)
                d->on = !timer_on;
            timer_left = 0;
            cfg.timer_pending = 0;
            go(HOME);
            transmit(*d, old);
            persist();
            break;
        }
        if (k == OK) {
            if (d->ac_timer_minutes) {
                d->ac_timer_minutes = 0;
                transmit(*d, old);
            }
            timer_left = minutes[timer_choice] * 60000;
            owner_device = cfg.current;
            cfg.timer_pending = !!timer_left;
            go(HOME);
            if (persist())
                message(timer_left ? "定时已设置" : "定时已取消");
        }
        break;
    }
}
static void status(void) {
    char buf[145];
    Device d = *device();
    snprintf(buf, sizeof buf,
             "AC-F051/1 dev=%u protocol=%u power=%u temp=%u mode=%u fan=%u swing=%u sleep=%u "
             "page=%u slots=64 last_edges=%u hz=%u\r\n",
             cfg.current + 1, d.proto, d.on, d.temp, d.mode, d.fan, d.swing, d.sleep, page, wave.n,
             wave.hz);
    uart(buf);
}
int main(void) {
    board_init();
    panel_on();
    powered = true;
    store_init();
    if (!config_load(&cfg)) {
        memset(&cfg, 0, sizeof cfg);
        cfg.dev[0] = factory(0);
        cfg.identity[0] = cfg.next_identity = 1;
    }
    go(HOME);
    if (cfg.timer_pending) {
        cfg.timer_pending = 0;
        persist();
        message("掉电定时已取消");
    }
    uart("AC-F051/1 READY\r\n");
    status();
    last_action = micros();
    unsigned prior = micros(), remainder = 0, display_min = 0;
    for (;;) {
        unsigned now = micros(), elapsed = now - prior;
        prior = now;
        remainder += elapsed;
        unsigned ms = remainder / 1000;
        remainder %= 1000;
        if (timer_left) {
            if (ms >= timer_left) {
                timer_left = 0;
                activate();
                Device *d = &cfg.dev[owner_device], old = *d;
                d->on = timer_on;
                transmit(*d, old);
                cfg.timer_pending = 0;
                persist();
                dirty = true;
            } else
                timer_left -= ms;
            unsigned m = (timer_left + 59999) / 60000;
            if (m != display_min) {
                dirty = true;
                display_min = m;
            }
        }
        int event = key_event();
        if (event >= 0)
            key(event & 15, (event & 16) != 0);
        int command = uart_get();
        if (command >= 0) {
            activate();
            if (command == '?' || command == 'P')
                status();
            else if (command == 'D') {
                debug = true;
                uart("AWAKE\r\n");
            } else if (command == 'N') {
                debug = false;
                uart("AUTO SLEEP\r\n");
            } else if (command == 'V') {
                char id[48];
                snprintf(id, sizeof id, "JEDEC=%06X owner=%u\r\n", nor_id(), scene_owner(slot));
                uart(id);
            } else if (command >= 'a' && command <= 'l')
                key(command - 'a', false);
        }
        now = micros();
        if (notice && now - notice_at > 2300000) {
            notice = 0;
            dirty = true;
        }
        if (lit && now - light_from > 3000000) {
            backlight(false);
            lit = false;
        }
        if (dirty && powered)
            draw();
        if (!debug && !key_busy() && micros() - last_action > 10000000) {
            if (powered) {
                panel_off();
                powered = false;
            }
            if (!timer_left) {
                idle_stop();
                activate();
                dirty = true;
            } else
                idle_tick();
        } else
            idle_tick();
    }
}
