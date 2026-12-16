#include <cstdio>
#include "../start_filter.h"
using namespace pandory;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main() {
    for (int len = 1; len <= 30; len++) {       // every press length: late, one unbroken pulse, never lost
        StartFilter f;
        int on = 0, first = -1, edges = 0;
        bool prev = false;
        for (int t = 0; t < 60; t++) {
            bool o = f.Step(t < len, false).start;
            if (o) { on++; if (first < 0) first = t; }
            if (o && !prev) edges++;
            prev = o;
        }
        CHECK(first == StartFilter::kHoldBack);
        CHECK(edges == 1);
        int want = len - StartFilter::kHoldBack;
        CHECK(on == (want > StartFilter::kPulse ? want : StartFilter::kPulse));
    }
    {   // chord, keys 3 frames apart: neither key gives anything
        StartFilter a, b;
        bool latched = false;
        int got = 0;
        for (int t = 0; t < 60; t++) {
            bool one = t < 30, two = t >= 3 && t < 40;
            if (t == 3 && ChordDown(true, false, one, latched)) { a.Cancel(); b.Cancel(); }
            ChordRelease(one, two, latched);
            if (latched) { a.Cancel(); b.Cancel(); }
            got += a.Step(one, false).start + b.Step(two, false).start;
        }
        CHECK(got == 0);
        CHECK(!latched);
        int again = 0;                           // presses work again afterwards
        for (int t = 0; t < 30; t++) again += a.Step(t < 20, false).start;
        CHECK(again > 0);
    }
    {   // a key held through a cancel stays dead
        StartFilter f;
        int got = 0;
        for (int t = 0; t < 4; t++) f.Step(true, false);
        f.Cancel();
        for (int t = 0; t < 40; t++) got += f.Step(true, false).start;
        CHECK(got == 0);
    }
    {   // cancelled in the same frame the key goes down (chord's second key, or a press as the menu closes)
        StartFilter f;
        f.Cancel();
        int got = 0;
        for (int t = 0; t < 40; t++) got += f.Step(true, false).start;
        CHECK(got == 0);
    }
    for (int len = 1; len <= 90; len++) {       // hold mode: every press length is exactly one of Start or Select
        StartFilter f;
        int st = 0, se = 0, st_edges = 0, se_edges = 0, st_first = -1, se_first = -1;
        StartOut prev = {false, false};
        for (int t = 0; t < 140; t++) {
            StartOut o = f.Step(t < len, true);
            CHECK(!(o.start && o.select));
            if (o.start) { st++; if (st_first < 0) st_first = t; }
            if (o.select) { se++; if (se_first < 0) se_first = t; }
            st_edges += o.start && !prev.start;
            se_edges += o.select && !prev.select;
            prev = o;
        }
        if (len <= StartFilter::kLong) {         // a tap: Start, when the key is let go
            CHECK(st == StartFilter::kPulse && st_edges == 1 && st_first == len && se == 0);
        } else {                                 // held: Select, for as long as it is held
            int want = len - StartFilter::kLong;
            CHECK(st == 0 && se_edges == 1 && se_first == StartFilter::kLong);
            CHECK(se == (want > StartFilter::kPulse ? want : StartFilter::kPulse));
        }
    }
    {   // hold mode: 1+2 gives neither Start nor Select, however long the keys stay down
        StartFilter a, b;
        bool latched = false;
        int got = 0;
        for (int t = 0; t < 120; t++) {
            bool one = t < 80, two = t >= 10 && t < 100;
            if (t == 10 && ChordDown(true, false, one, latched)) { a.Cancel(); b.Cancel(); }
            ChordRelease(one, two, latched);
            if (latched) { a.Cancel(); b.Cancel(); }
            StartOut x = a.Step(one, true), y = b.Step(two, true);
            got += x.start + x.select + y.start + y.select;
        }
        CHECK(got == 0);
    }
    {   // hold mode: a cancel drops a tap that is still being given
        StartFilter f;
        f.Step(true, true);
        CHECK(f.Step(false, true).start);
        f.Cancel();
        for (int t = 0; t < 10; t++) CHECK(!f.Step(false, true).start);
    }
    if (!fails) puts("start keys ok");
    return fails != 0;
}
