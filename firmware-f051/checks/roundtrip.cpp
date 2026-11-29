#include "../board.h"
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
int main() {
    unsigned passed = 0, total = 0;
    for (unsigned p = 0; p < 12; p++) {
        unsigned ok = 0;
        for (int mode = 0; mode < 5; mode++)
            for (int fan = 0; fan < 4; fan++)
                for (int power = 0; power < 2; power++) {
                    Device prev = {};
                    prev.valid = 1;
                    prev.proto = p;
                    prev.temp = 24;
                    prev.mode = mode;
                    prev.fan = fan;
                    prev.on = !power;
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
                    if (identify(&w, &scratch) == (int)p)
                        ok++;
                }
        std::printf("protocol %u: %u/40\n", p, ok);
        passed += ok;
        total += 40;
    }
    return passed != total;
}
