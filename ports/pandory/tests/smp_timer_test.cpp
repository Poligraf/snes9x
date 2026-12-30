// The sound CPU's timers: advance(n) against the original tick(), called n times. usage: see smp_timer_test.sh
#include <cstdio>
#include <cstdlib>
typedef unsigned char uint8;
struct SMP {
    template<unsigned f> struct Timer { bool enable; uint8 target, stage1_ticks, stage2_ticks, stage3_ticks; void tick(); void tick(unsigned); void advance(unsigned); };
    Timer<128> timer0, timer1; Timer<16> timer2; unsigned timer_clocks; void sync_timers();
};
#include TIMING
template<class T> static bool same(const T &a, const T &b) { return a.stage1_ticks == b.stage1_ticks && a.stage2_ticks == b.stage2_ticks && a.stage3_ticks == b.stage3_ticks; }
int main() {
    unsigned seed = 1, runs = 0; auto rnd = [&] { return seed = seed * 1103515245 + 12345, seed >> 8; };
    for (int i = 0; i < 40000; i++) {
        SMP a{}; auto set = [&](auto &t, unsigned f) { t.enable = rnd() % 8; t.target = rnd() % 4 ? rnd() : rnd() % 3; t.stage1_ticks = rnd() % f; t.stage2_ticks = rnd(); t.stage3_ticks = rnd() & 15; };
        set(a.timer0, 128); set(a.timer1, 128); set(a.timer2, 16); SMP b = a;
        for (int k = 0; k < 6; k++, runs++) {   // stretches as between two looks at a timer: a few clocks up to several pictures
            const unsigned n = rnd() % 3 ? rnd() % 300 : rnd() % 70000;
            for (unsigned c = 0; c < n;) {      // the original, in the steps the sound CPU takes
                const unsigned s = rnd() % 5 ? 1 : 2 + rnd() % 10; if (c + s > n) { a.timer0.tick(); a.timer1.tick(); a.timer2.tick(); c++; continue; }
                if (s == 1) { a.timer0.tick(); a.timer1.tick(); a.timer2.tick(); } else { a.timer0.tick(s); a.timer1.tick(s); a.timer2.tick(s); } c += s; }
            b.timer_clocks = n; b.sync_timers();
            if (!same(a.timer0, b.timer0) || !same(a.timer1, b.timer1) || !same(a.timer2, b.timer2)) { printf("FAIL: round %d.%d after %u clocks\n", i, k, n); return 1; }
            if (rnd() % 2) { a.timer0.target = b.timer0.target = rnd(); a.timer2.enable = b.timer2.enable = rnd() % 2; }
        }
    }
    printf("OK: %u stretches the same\n", runs);
}
