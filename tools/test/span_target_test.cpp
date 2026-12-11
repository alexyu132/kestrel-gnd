// Span-derived beam target + degraded trip criterion
// (display/span_target.hpp). No display needed.
#include "display/span_target.hpp"

#include <cmath>
#include <cstdio>

namespace {
int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
bool near(double a, double b, double eps = 1.0) { return std::fabs(a - b) <= eps; }
}  // namespace

int main() {
    using namespace display;

    // Tear classification at the measured geometry: margin p50
    // -2.5..-4.3 ms at span 10.1-11.6 ms / target 6 ms is
    // structural, never severe; -8 ms and deeper is severe.
    CHECK(classify_tear(500) == TearClass::Clean, "positive margin clean");
    CHECK(classify_tear(0) == TearClass::Clean, "zero margin clean");
    CHECK(classify_tear(-2500) == TearClass::Structural, "-2.5ms structural");
    CHECK(classify_tear(-4300) == TearClass::Structural, "-4.3ms structural");
    CHECK(classify_tear(-7999) == TearClass::Structural, "above severe line structural");
    CHECK(classify_tear(-8000) == TearClass::Severe, "-8ms severe");
    CHECK(classify_tear(-12000) == TearClass::Severe, "-12ms severe");

    // The gccbc268a failure: torn 58-60/s structural, refused ~0.
    // That second is not bad, however many such seconds repeat -
    // degraded duty from geometry alone is zero.
    CHECK(!degraded_bad_second(0, 0), "structural-only second not bad");
    CHECK(!degraded_bad_second(2, 1), "at budget not bad");
    CHECK(degraded_bad_second(3, 0), "severe over budget bad");
    CHECK(degraded_bad_second(0, 2), "refused over budget bad");

    // Span distribution: implausible samples dropped, p95 needs
    // the minimum window, p95 is the tail not the mean.
    {
        SpanDistribution d;
        CHECK(d.p95_us() < 0, "empty p95 -1");
        for (int i = 0; i < 119; ++i) d.add(10500);
        CHECK(d.p95_us() < 0, "under min samples p95 -1");
        d.add(0);
        d.add(20000);
        CHECK(d.size() == 119, "implausible dropped, size %zu", d.size());
        d.add(10500);
        CHECK(near(d.p95_us(), 10500), "flat p95 %.0f", d.p95_us());
        d.reset();
        CHECK(d.size() == 0 && d.p95_us() < 0, "reset clears");
    }
    {
        // 90% at 10 ms, 10% at 14 ms: mean 10.4, p95 in the tail.
        SpanDistribution d;
        for (int i = 0; i < 540; ++i) d.add(10000);
        for (int i = 0; i < 60; ++i) d.add(14000);
        CHECK(near(d.p95_us(), 14000), "tail p95 %.0f", d.p95_us());
        // Window is capped: old samples fall out.
        for (int i = 0; i < 600; ++i) d.add(9000);
        CHECK(d.size() == 600 && near(d.p95_us(), 9000),
              "window capped, p95 %.0f", d.p95_us());
    }

    // Derived target: clamp(span_p95 - 4 ms, 4, 8) ms, 0.5 ms steps.
    CHECK(span_derived_target_us(-1) < 0, "no p95 no derived");
    CHECK(near(span_derived_target_us(6000), 4000), "small span floors at 4");
    CHECK(near(span_derived_target_us(8000), 4000), "8ms span -> 4");
    CHECK(near(span_derived_target_us(10500), 6500), "10.5ms span -> 6.5");
    CHECK(near(span_derived_target_us(11600), 7500), "11.6ms span -> 7.5 (quantised)");
    CHECK(near(span_derived_target_us(13000), 8000), "13ms span caps at 8");
    CHECK(near(span_derived_target_us(16000), 8000), "huge span caps at 8");

    // Effective target: OFF is today's level exactly, at any span.
    CHECK(near(effective_beam_target_us(4000, false, false, 13000), 4000),
          "off = level 4");
    CHECK(near(effective_beam_target_us(6000, false, false, 13000), 6000),
          "off = loosened 6");
    // ON raises the level to the derived value, never lowers it:
    // a loosened walk above the derived value still wins.
    CHECK(near(effective_beam_target_us(4000, true, false, 11600), 7500),
          "on raises 4 -> derived 7.5");
    CHECK(near(effective_beam_target_us(6000, true, false, 9000), 6000),
          "on keeps loosened 6 over derived 5");
    CHECK(near(effective_beam_target_us(4000, true, false, -1), 4000),
          "on without samples = level");
    // Genlock semantics untouched by the derived raise.
    CHECK(near(effective_beam_target_us(4000, true, true, 13000), 4000),
          "genlock holds level");
    // TEAR front mode: Span Target ignored (flown worse there),
    // whatever the span; gated keeps it (above).
    CHECK(near(effective_beam_target_us(4000, true, false, 13000, true, false), 4000),
          "front ignores span target");
    CHECK(near(effective_beam_target_us(6000, true, false, 13000, true, false), 6000),
          "front loosened level stands, no span raise");
    // Front Phase: +3.0 ms (measured margin offset) in front mode
    // only; off is today exactly; gated ignores it; genlock 4/6.
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, true, true), 7000),
          "front phase on: level + 3ms");
    CHECK(near(effective_beam_target_us(6000, false, false, 13000, true, true), 9000),
          "front phase on loosened level");
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, false, true), 4000),
          "gated ignores front phase");
    CHECK(near(effective_beam_target_us(4000, false, true, 13000, true, true), 4000),
          "genlock holds level under front phase");
    // Both on in front: span ignored, front offset only - never stacked.
    CHECK(near(effective_beam_target_us(4000, true, false, 13000, true, true), 7000),
          "front both on: offset only, no span stack");

    if (failures) std::printf("span_target: %d failures\n", failures);
    else std::printf("span_target: all checks passed\n");
    return failures ? 1 : 0;
}
