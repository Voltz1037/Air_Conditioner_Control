#include "../board.h"
#include "../skyworth_replay.h"
#include "../catalog.h"
#include <cstdio>
#include <vector>
#include <utility>
extern "C" int identify(const Wave *, Wave *);
static std::vector<std::pair<bool, unsigned>> envelope;
static unsigned now, hz;
extern "C" uint32_t micros() { return now; }
extern "C" void ir_carrier(unsigned f) { hz = f; }
extern "C" void ir_pulse(unsigned active, unsigned us) {
    if (!us)
        return;
    if (!envelope.empty() && envelope.back().first == !!active)
        envelope.back().second += us;
    else
        envelope.emplace_back(active, us);
    now += us;
}
// Compare actual encoder output to every whole-degree recording used by the UI.
static int check_recordings() {
    unsigned proto, on, mode, fan, temp, n, passed[2] = {}, incomplete[2] = {}, short_header = 0,
                                            failed = 0;
    while (std::scanf("%u %u %u %u %u %u", &proto, &on, &mode, &fan, &temp, &n) == 6) {
        if ((proto != MI96_ID && proto != HUALING112_ID) || n > MAX_EDGES)
            return 2;
        Wave original = {}, scratch = {};
        original.hz = 38000;
        original.n = n;
        for (unsigned i = 0; i < n; i++) {
            unsigned tick;
            if (std::scanf("%u", &tick) != 1 || tick > 65535)
                return 2;
            original.ticks[i] = tick;
        }
        unsigned model = proto - MI96_ID;
        if (n != (proto == MI96_ID ? 99u : 227u)) {
            incomplete[model]++;
            continue;
        }
        // One JNV capture starts midway through the header. Confirm rejection
        // independently of all payload comparisons (normal header ~3.5 ms).
        if (proto == HUALING112_ID && original.ticks[0] * 4u < 2400) {
            short_header++;
            if (identify(&original, &scratch) >= 0)
                failed++;
            continue;
        }
        Device d = {};
        d.proto = proto;
        d.on = on;
        d.mode = mode;
        d.temp = temp;
        d.fan = fan;
        Device old = d;
        old.on = !on;
        envelope.clear();
        send_device(d, old);
        bool valid = envelope.size() >= n && identify(&original, &scratch) == (int)proto;
        for (unsigned i = 0; valid && i < n; i++) {
            unsigned actual = envelope[i].second, ref = original.ticks[i] * 4;
            unsigned diff = actual > ref ? actual - ref : ref - actual;
            if (diff > 100 + ref / 5)
                valid = false;
        }
        if (valid)
            passed[model]++;
        else {
            if (failed < 25)
                std::printf("capture mismatch p%u on%u m%u f%u t%u decoded=%d\n", proto, on, mode,
                            fan, temp, identify(&original, &scratch));
            failed++;
        }
    }
    std::printf("Published captures: Xiaomi=%u Hualing=%u incomplete/extra-length=%u/%u short "
                "header=%u mismatches=%u\n",
                passed[0], passed[1], incomplete[0], incomplete[1], short_header, failed);
    return failed || !passed[0] || !passed[1];
}
int main(int argc, char **) {
    if (argc > 1)
        return check_recordings();
    unsigned passed = 0, total = 0;
    for (unsigned p = 0; p < CHANGHONG_LEARN; p++) {
        unsigned ok = 0, attempts = 0;
        for (int mode = 0; mode < 5; mode++)
            for (int fan = 0; fan < 4; fan++)
                for (int power = 0; power < 2; power++) {
                    if ((p == MI96_ID && mode == 0) || (p == HUALING112_ID && mode == 4))
                        continue;
                    Device prev = {};
                    prev.valid = 1;
                    prev.proto = p;
                    prev.temp = 24;
                    prev.mode = mode;
                    prev.fan = fan;
                    prev.on = !power;
                    attempts++;
                    Device d = prev;
                    d.on = power;
                    d.temp = 26;
                    envelope.clear();
                    send_device(d, prev);
                    Wave w = {}, scratch = {};
                    w.hz = hz;
                    for (auto &e : envelope) {
                        if (w.n >= MAX_EDGES)
                            break;
                        w.ticks[w.n++] = (e.second + 2) / 4;
                    }
                    if (w.n % 2 == 0 && w.n)
                        w.n--;
                    if (skyworth_timed_copy(&w, &scratch)) {
                        std::fprintf(stderr, "Unexpected TV match on AC profile %u\n", p);
                        return 3;
                    }
                    int actual = identify(&w, &scratch);
                    if (actual != (int)protocol_family(p) && attempts == 1)
                        std::printf("ID %u first decoded as %d, %u segments\n", p, actual, w.n);
                    if (actual == (int)protocol_family(p))
                        ok++;
                }
        std::printf("protocol %u: %u/%u\n", p, ok, attempts);
        passed += ok;
        total += attempts;
    }
    return passed != total;
}
