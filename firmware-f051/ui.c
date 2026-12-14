#include "store.h"
#include "catalog.h"
#include "skyworth_replay.h"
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
    TRY = 8,           /* Preserve page numbers reported over UART. */
    DELETE_SCENE = 10,
    DELETE_DEVICE,
    TIMERS,
    PROFILES
};
extern Device decoded_state;
extern int identify(const Wave *, Wave *);
static int recognized = -1;
static enum Page page;
static struct {
    enum Page page;
    unsigned index;
} parents[4]; /* HOME -> MAIN -> DEVICES -> BRANDS -> PROFILES */
static unsigned parent_count;
static Config cfg;
static Wave wave;
static union {
    Wave decoded;
    IrTrace trace;
} scratch;
static unsigned index_, slot, target, option, timer_choice, owner_device;
static uint32_t timer_left, last_action;
static bool timer_on, powered, debug, dirty, trace_armed, temporary;
static const char *notice;
static unsigned notice_at;
static const char *const profiles[PROFILE_COUNT] = {
    "海尔 AC",     "海尔 YRW02",   "海尔 160",    "海尔 176A",    "格力 YAW1F", "美的 48",
    "美的 COOLIX", "TCL 112",      "格力 YAP0F8", "大金 280",     "大金 152",   "松下 RKR",
    "格力 YBOFB",  "格力 YX1FSF",  "海尔 176B",   "奥克斯 YKR-T", "科龙 48",    "海信/科龙 168",
    "F3C1/TCL96",  "华凌 JNV/112", "TCL GZ055",   "长虹 学习"};
typedef struct {
    const char *name;
    uint8_t count, codes[5];
} Brand;
static const Brand menu_brands[] = {
    {"格力", 4, {GREE_ID, GREE_YBOFB, GREE_YX1FSF, KELVINATOR_ID}},
    {"美的", 2, {MIDEA_ID, COOLIX_ID}},
    {"小米/米家", 1, {MI96_ID}},
    {"华凌", 1, {HUALING112_ID}},
    {"海尔", 5, {HAIER72_ID, HAIER_YRW_ID, HAIER160_ID, HAIER176_ID, HAIER176_B}},
    {"奥克斯", 1, {AUX_ELECTRA}},
    {"海信", 1, {KELON168_ID}},
    {"TCL", 3, {TCL112_ID, TCL_GZ_ID, MI96_ID}},
    {"科龙", 2, {KELON48_ID, KELON168_ID}},
    {"长虹", 1, {CHANGHONG_LEARN}},
    {"大金", 2, {DAIKIN_ID, DAIKIN152_ID}},
    {"松下", 1, {PANASONIC_ID}}};
static unsigned brand_index;
static unsigned selected_id(void) { return menu_brands[brand_index].codes[index_]; }
static const char *rooms[] = {"卧室", "客厅", "书房", "客房"};
static const char *modes[] = {"自动", "制冷", "制热", "除湿", "送风"};
static const char *fans[] = {"自动", "低", "中", "高"};
static const char *angles[] = {"关", "自动", "上", "中", "下"};
static bool native_timer;
static const unsigned native_steps[] = {0, 1, 2, 3, 4, 6, 8, 12};
static unsigned timer_mins(void) {
    return native_steps[timer_choice] *
           (protocol_family(cfg.dev[cfg.current].proto) == GREE_ID ? 30 : 20);
}
static const char *opts[] = {"强劲", "静音", "灯光", "节能", "健康", "清洁", "左右摆风"};
static const uint8_t capabilities[PROFILE_COUNT] = {16, 83,  55,  83, 109, 47, 37, 95, 119, 107, 11,
                                                    83, 109, 109, 83, 103, 1,  5,  0,  0,   93,  0};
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
static void show_page(enum Page p, unsigned selection) {
    page = p;
    index_ = selection;
    notice = 0;
    dirty = true;
}
static void go(enum Page p) {
    if (p == HOME)
        parent_count = 0;
    else {
        if (parent_count == sizeof parents / sizeof parents[0])
            return;
        parents[parent_count].page = page;
        parents[parent_count].index = index_;
        parent_count++;
    }
    show_page(p, 0);
}
static void go_back(void) {
    if (parent_count) {
        parent_count--;
        show_page(parents[parent_count].page, parents[parent_count].index);
    }
}
static void activate(void) {
    if (!powered) {
        key_set_sleep(false);
        panel_on();
        powered = true;
        dirty = true;
    }
    backlight(cfg.backlight_enabled);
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
/* Keep the labels at fixed positions while the cursor moves within a list. */
static void menu_list(const char *title, const char *const *items, unsigned count,
                      unsigned selected, const char *hint) {
    const unsigned rows = hint ? 2 : 3;
    const unsigned first = selected - selected % rows;
    line(0, notice ? notice : title);
    for (unsigned row = 0; row < rows; row++) {
        const unsigned i = first + row;
        char item[64] = "";
        if (i < count)
            snprintf(item, sizeof item, "%c %s", i == selected ? '>' : ' ', items[i]);
        line(row + 1, item);
    }
    if (hint) line(3, hint);
}
static void draw_device_list(void) {
    char labels[4][48];
    const char *items[4];
    for (unsigned i = 0; i < 4; i++) {
        snprintf(labels[i], sizeof labels[i], "%s %s", rooms[i],
                 cfg.dev[i].valid ? profiles[cfg.dev[i].proto] : "空档案");
        items[i] = labels[i];
    }
    menu_list("设备档案", items, 4, target, NULL);
}
static void draw_option_list(Device v) {
    char labels[7][32];
    const char *items[7];
    unsigned count = 0, selected = 0;
    for (unsigned i = 0; i < 7; i++) {
        if (!(capabilities[v.proto] & (1u << i))) continue;
        if (i == option) selected = count;
        snprintf(labels[count], sizeof labels[count], "%s %s", opts[i],
                 (v.extras & (1u << i)) ? "开" : "关");
        items[count] = labels[count];
        count++;
    }
    menu_list("附加功能", items, count, selected, NULL);
}
static uint32_t last_draw_us;
static void draw(void) {
    uint32_t start = micros();
    char a[64] = {0}, b[64] = {0}, c[64] = {0};
    const char *d = "温度选 确认 返回";
    Device v = *device();
    unsigned own;
    switch (page) {
    case HOME:
        if (v.proto == CHANGHONG_LEARN) {
            strcpy(a, rooms[cfg.current]);
            strcpy(b, "长虹 学习档案");
            strcpy(c, "学习录制 场景回放");
            break;
        }
        snprintf(a, sizeof a, "%s %s", rooms[cfg.current], profiles[v.proto]);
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
        menu_list("菜单", menus, sizeof menus / sizeof menus[0], index_, NULL);
        goto done;
    case DEVICES:
        draw_device_list();
        goto done;
    case BRANDS: {
        const char *items[sizeof menu_brands / sizeof menu_brands[0]];
        for (unsigned i = 0; i < sizeof items / sizeof items[0]; i++)
            items[i] = menu_brands[i].name;
        menu_list("选择空调品牌", items, sizeof items / sizeof items[0], index_, NULL);
        goto done;
    }
    case PROFILES: {
        const Brand *brand = &menu_brands[brand_index];
        const char *items[sizeof brand->codes / sizeof brand->codes[0]];
        for (unsigned i = 0; i < brand->count; i++)
            items[i] = brand_index == 7 && brand->codes[i] == MI96_ID
                         ? "TCL 96 试配" : profiles[brand->codes[i]];
        menu_list(brand->name, items, brand->count, index_,
                  selected_id() == CHANGHONG_LEARN ? "使用原遥控学习" : "电源试发 确认保存");
        goto done;
    }
    case OPTIONS:
        draw_option_list(v);
        goto done;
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
    case TRY:
        strcpy(a, recognized >= 0 ? profiles[recognized] : "原始波形");
        snprintf(b, sizeof b, "%u Hz  %u段", wave.hz, wave.n);
        if (recognized >= 0)
            snprintf(c, sizeof c, "%s %u C 确认试发", decoded_state.on ? "开" : "关",
                     decoded_state.temp);
        else
            strcpy(c, "对准空调 确认试发");
        d = temporary ? "RAM TEST" : "场景已保存";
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
done:
    dirty = false;
    last_draw_us = micros() - start;
}
static Device factory(unsigned protocol) {
    Device v = {.valid = 1, .proto = protocol, .temp = 26, .mode = 1};
    return v;
}
static unsigned cycle(unsigned x, int delta, unsigned n) { return (x + n + delta) % n; }
static bool fixed_temperature(const Device *d) {
    return (d->proto == MI96_ID && d->mode == 4) ||
           (d->proto == HUALING112_ID && (d->mode == 0 || d->mode == 3));
}
static unsigned nextopt(unsigned p, unsigned from, int step) {
    do {
        from = cycle(from, step, 7);
    } while (!(capabilities[p] & (1u << from)));
    return from;
}
static void report_capture(const Wave *w, int result) {
    char text[140];
    if (result) {
        snprintf(text, sizeof text, "IRLEARN result=%d\r\n", result);
        uart(text);
        return;
    }
    const unsigned split_us = 30000, report_us = 5000;
    unsigned groups = 1, gaps = 0, longest = 0;
    for (unsigned i = 1; i < w->n; i += 2) {
        unsigned us = 4u * w->ticks[i];
        if (us > longest)
            longest = us;
        gaps += us >= report_us;
        groups += us >= split_us;
    }
    snprintf(text, sizeof text,
             "IRLEARN result=0 hz=%u segments=%u groups_est=%u split_us=%u gaps=%u max_gap_us=%u\r\n",
             (unsigned)w->hz, (unsigned)w->n, groups, split_us, gaps, longest);
    uart(text);
    for (unsigned i = 1; i < w->n; i += 2) {
        unsigned us = 4u * w->ticks[i];
        if (us >= report_us) {
            snprintf(text, sizeof text, "IRGAP segment=%u us=%u\r\n", i + 1, us);
            uart(text);
        }
    }
    uart("IRLEARN END\r\n");
}
static void report_trace(unsigned number, int result, const IrTrace *trace) {
    char text[144];
    unsigned rail_windows = 0;
    for (unsigned i = 0; i < trace->count; i++)
        rail_windows += trace->windows[i].low == 0 || trace->windows[i].high == 4095;
    snprintf(text, sizeof text,
             "IRTRACE slot=%02u result=%d windows=%u sample_ns=%u window_samples=%u mark_gate=%u space_gate=%u rail_windows=%u\r\n",
             number, result, trace->count, (unsigned)IR_SAMPLE_NS, (unsigned)IR_WINDOW_SAMPLES,
             trace->mark_threshold, trace->space_threshold, rail_windows);
    uart(text);
    snprintf(text, sizeof text, "IRADJUST adjusted=%u max_shift_us=%u\r\n", trace->adjusted_marks,
             4u * trace->max_shift_ticks);
    uart(text);
    for (unsigned i = 0; i < trace->count; i++) {
        const IrTraceWindow *window = &trace->windows[i];
        unsigned sample = trace->first_sample + i * IR_WINDOW_SAMPLES;
        unsigned gate = window->was_mark ? trace->space_threshold : trace->mark_threshold;
        int edge_sample = window->edge_confirmed ? (int)sample - 2 * IR_WINDOW_SAMPLES : -1;
        snprintf(text, sizeof text,
                 "IRWIN sample=%u span=%u gate=%u lo=%u hi=%u was_mark=%u edge_sample=%d\r\n",
                 sample, (unsigned)(window->high - window->low), gate, (unsigned)window->low,
                 (unsigned)window->high, (unsigned)window->was_mark, edge_sample);
        uart(text);
    }
    uart("IRTRACE END\r\n");
}

static void report_wave(unsigned number, const Wave *saved) {
    char text[48];
    for (unsigned first = 0; first < saved->n; first += 16) {
        snprintf(text, sizeof text, "IRWAVE slot=%02u first=%u ticks=", number, first + 1);
        uart(text);
        unsigned end = first + 16;
        if (end > saved->n)
            end = saved->n;
        for (unsigned i = first; i < end; i++) {
            snprintf(text, sizeof text, "%s%u", i == first ? "" : ",", (unsigned)saved->ticks[i]);
            uart(text);
        }
        uart("\r\n");
    }
}
static void dump_scene(unsigned number) {
    char text[100];
    unsigned index = number - 1;
    unsigned owner = scene_owner(index);
    if (!owner || !scene_read(index, owner, &scratch.decoded)) {
        snprintf(text, sizeof text, "IRSCENE slot=%02u result=unavailable\r\n", number);
        uart(text);
        return;
    }

    const Wave *saved = &scratch.decoded;
    snprintf(text, sizeof text,
             "IRSCENE slot=%02u result=ok owner=%u hz=%u segments=%u tick_us=4\r\n",
             number, owner, (unsigned)saved->hz, (unsigned)saved->n);
    uart(text);
    report_wave(number, saved);
}
/* Both the immediate preview and the saved-scene path use this function.
 * Trace reporting and identification have finished using the scratch union. */
static void replay_scene(bool generic) {
    /* Only pre-IR3 records use the old compatibility correction. */
    bool timed = !generic && skyworth_timed_copy(&wave, &scratch.decoded);
    replay(timed ? &scratch.decoded : &wave);
    if (debug)
        uart(generic ? "IRPLAY GENERIC\r\n" : timed ? "IRPLAY 7070 NORMALIZED\r\n" : "IRPLAY RAW\r\n");
}

static void learn(bool test_only) {
    line(0, "请发原遥控指令");
    line(1, "原遥控对准灯头");
    line(2, "等待十五秒");
    line(3, "");
    IrTrace *trace = (trace_armed || test_only) ? &scratch.trace : NULL;
    trace_armed = false;
    int r = capture(&wave, trace);
    if (debug || trace)
        report_capture(&wave, r);
    if (trace) {
        if (!r)
            report_wave(test_only ? 0 : slot + 1, &wave);
        report_trace(test_only ? 0 : slot + 1, r, trace);
    }
    last_action = micros();
    dirty = true;
    if (r == -5)
        return;
    if (r) {
        message(r == -6   ? "未收到 请重试"
                : r == -2 ? "信号溢出"
                : r == -4 ? "环境过亮"
                          : "波形无效");
        return;
    }
    if (!test_only && !scene_save(slot, cfg.identity[cfg.current], &wave)) {
        message("保存失败");
        return;
    }
    temporary = test_only;
    recognized = identify(&wave, &scratch.decoded);
    go(TRY);
    if (!test_only)
        message("场景已保存");
}
static void brand_save(unsigned id) {
    bool fresh = !cfg.dev[target].valid || cfg.dev[target].proto != id;
    if (fresh) {
        if (timer_left && owner_device == target) {
            timer_left = 0;
            cfg.timer_pending = 0;
        }
        cfg.dev[target] = factory(id);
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
        cfg.backlight_enabled ^= 1;
        backlight(cfg.backlight_enabled);
        persist();
        return;
    }
    if (k == LEARN && page != HOME) {
        go_back();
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
        if (d->proto == CHANGHONG_LEARN) {
            message("请用学习或场景");
            return;
        }
        if (k == TIMER) {
            timer_on = !d->on;
            native_timer = protocol_family(d->proto) == GREE_ID || d->proto == 7;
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
            if (fixed_temperature(d)) {
                message("此模式温度固定");
                return;
            }
            unsigned low = d->proto == KELON48_ID             ? 18
                           : (d->proto == 5 || d->proto == 6) ? 17
                                                              : 16,
                     high = d->proto == KELON48_ID || d->proto == KELON168_ID ||
                                    d->proto == AUX_ELECTRA
                                ? 32
                            : (d->proto == 7 || d->proto == MI96_ID || d->proto == HUALING112_ID ||
                               d->proto == TCL_GZ_ID)
                                ? 31
                                : 30;
            if (d->temp + step < (int)low || d->temp + step > (int)high) {
                message("温度已到边界");
                return;
            }
            d->temp += step;
            d->on = 1;
        } else if (k == MODE) {
            do {
                d->mode = (d->mode + 1) % 5;
            } while ((d->proto == MI96_ID && d->mode == 0) ||
                     (d->proto == HUALING112_ID && d->mode == 4));
            if (fixed_temperature(d))
                d->temp = 24;
            if (d->proto == MI96_ID && d->mode == 3)
                d->fan = 1;
            d->on = 1;
        } else if (k == FAN) {
            if (d->proto == MI96_ID && d->mode == 3) {
                message("除湿风速固定");
                return;
            }
            d->fan = (d->fan + 1) % 4;
            d->on = 1;
        } else if (k == SWING) {
            if (d->proto == MI96_ID || d->proto == HUALING112_ID) {
                message("此型号无摆风码");
                return;
            }
            unsigned family = protocol_family(d->proto);
            d->swing = (d->swing + 1) %
                       ((family < 5 || family == 7 || family == 11 || family == TCL_GZ_ID) ? 5 : 2);
            d->on = 1;
        } else if (k == SLEEP) {
            if (protocol_family(d->proto) >= 7 && d->proto != KELON48_ID &&
                d->proto != KELON168_ID) {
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
            break;
        case 2:
            if (!capabilities[d->proto]) {
                message("此型号无附加功能");
                break;
            }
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
            index_ = cycle(index_, step, sizeof(menu_brands) / sizeof(menu_brands[0]));
        if (k == OK) {
            brand_index = index_;
            go(PROFILES);
            for (unsigned i = 0; i < menu_brands[brand_index].count; i++)
                if (cfg.dev[target].valid &&
                    menu_brands[brand_index].codes[i] == cfg.dev[target].proto)
                    index_ = i;
        }
        break;
    case PROFILES:
        if (step)
            index_ = cycle(index_, step, menu_brands[brand_index].count);
        if (k == POWER) {
            if (selected_id() == CHANGHONG_LEARN) {
                message("请先按确认建档");
                break;
            }
            Device test = factory(selected_id());
            test.on = 1;
            transmit(test, factory(selected_id()));
        }
        if (k == OK)
            brand_save(selected_id());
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
        bool generic;
        if (scene_read_mode(slot, cfg.identity[cfg.current], &wave, &generic)) {
            replay_scene(generic);
            message("场景已发射");
        } else
            message("无本设备场景");
        break;
    case TRY:
        if (k == OK) {
            replay_scene(true);
            message("场景已发射");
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
        if (k == MODE && (protocol_family(d->proto) == GREE_ID || d->proto == 7))
            native_timer = !native_timer;
        if (k == OK && native_timer) {
            d->ac_timer_minutes = timer_mins();
            d->ac_timer_on = timer_on;
            if (protocol_family(d->proto) == GREE_ID && d->ac_timer_minutes)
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
             "AC-F051/1.3-IR3 dev=%u protocol=%u power=%u temp=%u mode=%u fan=%u swing=%u sleep=%u "
             "page=%u slots=64 last_edges=%u hz=%u\r\n",
             cfg.current + 1, d.proto, d.on, d.temp, d.mode, d.fan, d.swing, d.sleep, page, wave.n,
             wave.hz);
    uart(buf);
    if (page == BRANDS || page == PROFILES) {
        unsigned bi = page == BRANDS ? index_ : brand_index;
        snprintf(buf, sizeof buf, "BRAND=%u %s PROFILE=%d\r\n", bi, menu_brands[bi].name,
                 page == PROFILES ? (int)selected_id() : -1);
        uart(buf);
    }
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
    backlight(cfg.backlight_enabled);
    go(HOME);
    if (cfg.timer_pending) {
        cfg.timer_pending = 0;
        persist();
        message("掉电定时已取消");
    }
    uart("AC-F051/1.3-IR3 READY\r\n");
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
        if (!powered && key_wake_requested())
            activate();
        int event = key_event();
        if (event >= 0)
            key(event & 15, (event & 16) != 0);
        int command = uart_get();
        if (command >= 0) {
            activate();
            if (command == '?' || command == 'P')
                status();
            else if (command == 'F') {
                char timing[32];
                snprintf(timing, sizeof timing, "DRAW_US=%u\r\n", last_draw_us);
                uart(timing);
            } else if (command == 'D') {
                debug = true;
                uart("AWAKE\r\n");
            } else if (command == 'N') {
                debug = false;
                uart("AUTO SLEEP\r\n");
            } else if (command == 'G' && debug && page == HOME && !timer_left) {
                uart("IRTEST RAM\r\n");
                learn(true);
            } else if (command == 'T') {
                trace_armed = true;
                uart("IRTRACE ARMED\r\n");
            } else if (command == 'V') {
                char id[48];
                snprintf(id, sizeof id, "JEDEC=%06X owner=%u\r\n", nor_id(), scene_owner(slot));
                uart(id);
            } else if (command == 'W') {
                dump_scene(3);
                for (unsigned number = 5; number <= 10; number++)
                    dump_scene(number);
                uart("IRSCENE END\r\n");
            } else if (command == 'K')
                key(OK, true);
            else if (command >= 'a' && command <= 'l')
                key(command - 'a', false);
        }
        now = micros();
        if (notice && now - notice_at > 2300000) {
            notice = 0;
            dirty = true;
        }
        if (dirty && powered)
            draw();
        if (!key_busy() && micros() - last_action >= 10000000u) {
            if (debug) {
                backlight(false);
                idle_tick();
                continue;
            }
            if (powered) {
                key_set_sleep(true);
                panel_off();
                powered = false;
            }
            if (!timer_left) {
                idle_stop();
                activate();
            } else
                idle_tick();
        } else
            idle_tick();
    }
}
