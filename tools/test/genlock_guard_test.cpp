// Fast genlock underrun guard (display/genlock_guard.hpp): the trip and
// reset logic, fed with one second's median slack, refresh, and late
// flips per call - no display needed.
#include "display/genlock_guard.hpp"

#include <cstdio>

namespace {
int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

const double P = 16667;  // 60 Hz refresh, us

// A healthy second: median on the 4 ms beam target, no late flips.
bool healthy(display::GenlockGuard& g) { return g.trip(4000, P, 0); }
}  // namespace

int main() {
    // Healthy flight never trips, however long.
    {
        display::GenlockGuard g;
        bool tripped = false;
        for (int s = 0; s < 600 && !tripped; ++s) tripped = healthy(g);
        CHECK(!tripped, "healthy flight trips");
    }
    // A median inside the near window trips on the third consecutive
    // second, not before.
    {
        display::GenlockGuard g;
        CHECK(!g.trip(2000, P, 0), "median 2000 trips on the 1st second");
        CHECK(!g.trip(2000, P, 0), "median 2000 trips on the 2nd second");
        CHECK(g.trip(2000, P, 0), "median 2000 does not trip on the 3rd second");
    }
    // The wrapped side: a median just past the deadline is the same
    // collapse (slack near the refresh, not near zero).
    {
        display::GenlockGuard g;
        CHECK(!g.trip(14500, P, 0), "median 14500 trips on the 1st second");
        CHECK(!g.trip(14500, P, 0), "median 14500 trips on the 2nd second");
        CHECK(g.trip(14500, P, 0), "median 14500 does not trip on the 3rd second");
    }
    // The window edge: 2500 is inside (the near window is < 2500... no -
    // the code's near test is x < 2500, so 2500 itself is outside), 2499
    // inside, 2500 outside, and refresh-2500 likewise.
    {
        display::GenlockGuard g;
        CHECK(!g.trip(2500, P, 0) && !g.trip(2500, P, 0) && !g.trip(2500, P, 0),
              "median exactly 2500 trips (it is outside the near window)");
        display::GenlockGuard h;
        CHECK(!h.trip(2499, P, 0) && !h.trip(2499, P, 0) && h.trip(2499, P, 0),
              "median 2499 does not trip on the 3rd second");
        display::GenlockGuard w;
        CHECK(!w.trip(P - 2500, P, 0) && !w.trip(P - 2500, P, 0) && !w.trip(P - 2500, P, 0),
              "median exactly refresh-2500 trips");
    }
    // Intermittent bad seconds do not accumulate: the count is
    // consecutive, and a good second clears it.
    {
        display::GenlockGuard g;
        CHECK(!g.trip(2000, P, 0), "intermittent: 1st bad trips");
        CHECK(!g.trip(2000, P, 0), "intermittent: 2nd bad trips");
        CHECK(!g.trip(4000, P, 0), "intermittent: good second trips");
        CHECK(!g.trip(2000, P, 0), "intermittent: bad after good trips (1st)");
        CHECK(!g.trip(2000, P, 0), "intermittent: bad after good trips (2nd)");
        CHECK(g.trip(2000, P, 0), "intermittent: 3rd consecutive bad does not trip");
    }
    // A late-flip spike trips at once, in a single second.
    {
        display::GenlockGuard g;
        CHECK(g.trip(4000, P, 11), "11 late flips in a second do not trip");
    }
    // 10 late flips is the budget, not a trip - a storm second in
    // single digits must not fall back.
    {
        display::GenlockGuard g;
        bool tripped = false;
        for (int s = 0; s < 30 && !tripped; ++s) tripped = g.trip(4000, P, 10);
        CHECK(!tripped, "10 late flips a second trips");
    }
    // A spike trips even with a healthy median (the collapse signal and
    // the median signal are independent).
    {
        display::GenlockGuard g;
        CHECK(g.trip(4000, P, 30), "30 late flips with a healthy median do not trip");
    }
    // Reset clears the consecutive count, and a trip resets it too: after
    // either, two bad seconds are not a trip.
    {
        display::GenlockGuard g;
        CHECK(!g.trip(2000, P, 0) && !g.trip(2000, P, 0), "reset test: setup trips");
        g.reset();
        CHECK(!g.trip(2000, P, 0) && !g.trip(2000, P, 0), "reset does not clear the count");
        display::GenlockGuard h;
        CHECK(!h.trip(2000, P, 0) && !h.trip(2000, P, 0) && h.trip(2000, P, 0),
              "trip test: setup does not trip");
        CHECK(!h.trip(2000, P, 0) && !h.trip(2000, P, 0),
              "trip does not reset the count");
    }

    if (failures) std::printf("%d failure(s)\n", failures);
    else std::printf("genlock_guard: all checks passed\n");
    return failures ? 1 : 0;
}
