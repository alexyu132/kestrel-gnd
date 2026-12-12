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
    CHECK(near(effective_beam_target_us(4000, true, false, 13000, true, 0), 4000),
          "front ignores span target");
    CHECK(near(effective_beam_target_us(6000, true, false, 13000, true, 0), 6000),
          "front loosened level stands, no span raise");
    // Phase Target dial: 0 is today exactly (Front Phase OFF),
    // +3 is Front Phase ON exactly, in front mode only; gated
    // ignores it; genlock keeps 4/6.
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, true, 0), 4000),
          "phase target 0 = today, level 4");
    CHECK(near(effective_beam_target_us(6000, false, false, 13000, true, 0), 6000),
          "phase target 0 = today, loosened 6");
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, true, 3), 7000),
          "phase target +3 = old Front Phase ON");
    CHECK(near(effective_beam_target_us(6000, false, false, 13000, true, 3), 9000),
          "phase target +3 on loosened level");
    // The A/B steps: -3 latency-side control, +5/+8 toward the
    // margin p50 +3..+5 ms aim.
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, true, -3), 1000),
          "phase target -3: level - 3ms");
    CHECK(near(effective_beam_target_us(6000, false, false, 13000, true, -3), 3000),
          "phase target -3 on loosened level");
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, true, 5), 9000),
          "phase target +5");
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, true, 8), 12000),
          "phase target +8");
    CHECK(near(effective_beam_target_us(6000, false, false, 13000, true, 8), 14000),
          "phase target +8 loosened lands on the 14ms clamp");
    // Saturation: the effective target never leaves 0.5..14 ms,
    // so -4..-6 on the 4 ms level all land on 0.5 ms and the
    // panel lock's phase cannot rotate through the wrap.
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, true, -4), 500),
          "phase target -4 saturates at 0.5ms");
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, true, -6), 500),
          "phase target -6 saturates at 0.5ms");
    CHECK(near(effective_beam_target_us(6000, false, false, 13000, true, -6), 500),
          "phase target -6 loosened saturates at 0.5ms");
    CHECK(near(effective_beam_target_us(6000, false, false, 13000, true, -5), 1000),
          "phase target -5 loosened still steps");
    // Out-of-range dial values clamp to the dial, never past it.
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, true, 99), 12000),
          "phase target 99 clamps to +8");
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, true, -99), 500),
          "phase target -99 clamps to -6 then saturates");
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, false, 8), 4000),
          "gated ignores phase target");
    CHECK(near(effective_beam_target_us(4000, false, false, 13000, false, -6), 4000),
          "gated ignores negative phase target");
    CHECK(near(effective_beam_target_us(4000, false, true, 13000, true, 8), 4000),
          "genlock holds level under phase target");
    // Span Target on in front: span ignored, dial only - never stacked.
    CHECK(near(effective_beam_target_us(4000, true, false, 13000, true, 3), 7000),
          "front span+dial: dial only, no span stack");
    // Dial clamp + stored-setting migration: explicit stored
    // value wins (0 included), legacy Front Phase ON -> +3,
    // legacy OFF/absent -> 0.
    CHECK(clamp_phase_target_ms(-6) == -6 && clamp_phase_target_ms(8) == 8,
          "dial ends stand");
    CHECK(clamp_phase_target_ms(-7) == -6 && clamp_phase_target_ms(9) == 8,
          "dial clamps past the ends");
    CHECK(resolve_phase_target_ms(false, 0, false) == 0,
          "migration: nothing stored = today");
    CHECK(resolve_phase_target_ms(false, 0, true) == 3,
          "migration: legacy Front Phase ON = +3");
    CHECK(resolve_phase_target_ms(true, 0, true) == 0,
          "migration: explicit 0 beats legacy ON");
    CHECK(resolve_phase_target_ms(true, 5, false) == 5,
          "migration: stored +5 stands");
    CHECK(resolve_phase_target_ms(true, -3, true) == -3,
          "migration: stored -3 beats legacy ON");
    CHECK(resolve_phase_target_ms(true, 99, false) == 8,
          "migration: stored 99 clamps to +8");
    CHECK(resolve_phase_target_ms(true, -99, false) == -6,
          "migration: stored -99 clamps to -6");

    if (failures) std::printf("span_target: %d failures\n", failures);
    else std::printf("span_target: all checks passed\n");
    return failures ? 1 : 0;
}
