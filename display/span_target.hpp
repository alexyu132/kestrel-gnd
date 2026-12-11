#pragma once
// Span-derived beam target + degraded trip criterion
// (display/ar9311_screen.cpp), as pure logic so the maths is tested
// without a display (tools/test/span_target_test.cpp), like
// display/slack_floor.hpp.
//
// Why: at 1080p the measured strip span (strip 0 decoded to last
// strip decoded) is 10.1-11.6 ms, not the 6.8 ms the beam target was
// designed for. With the loosened 6 ms target the adopt margin
// (beam reach of the last strip's first row, less the whole
// picture's decode end) sits at p50 -2.5..-4.3 ms: negative on
// essentially every picture, torn 58-60/s, while no tear is visible
// and presented cadence is mostly 1x. The old degraded trip
// (torn > 2/s, 2 consecutive seconds) therefore trips on geometry,
// not on link instability: 15 trips, 31% degraded duty, latency
// alternating ~36 ms racing / 52-53 ms degraded. That duty cycle is
// the stutter.
//
// Two fixes, separable on the bench:
//
// 1. The trip criterion distinguishes a visible tear from negative
//    margin bookkeeping. A margin a few ms negative at this span is
//    structural - the last strip lands after the beam passed its
//    first row on every picture, torn or not as far as the eye
//    reads it - and must never trip degraded mode by itself, at any
//    rate. Only a severe tear counts: margin at or below
//    kSevereTearMarginUs (-8 ms, about half a refresh past the
//    boundary - the bottom band a whole refresh stale, which is
//    link/phase instability, not span geometry). Refused pictures
//    (gated mode) keep their old budget. Trip hysteresis is
//    unchanged: 2 consecutive bad seconds, 5 s hold, 10 s restore
//    grace. Structural tears are still counted and logged
//    (torn-all), so the margin distribution stays visible; they
//    just do not suspend racing. Slack Floor's clean-second rule
//    reads the severe count for the same reason: zero structural
//    tears is unearnable at 1080p span and would block every
//    step-down forever, while a severe tear is real pressure.
//
// 2. Span Target (DISPLAY > ADVANCED, default OFF = today's
//    behaviour exactly): the beam target derives from the measured
//    span distribution, target = clamp(span_p95 - 4 ms, 4, 8) ms
//    (phase-compensation-reliability section 4: feasible target is
//    span less the beam-reach allowance; 8 ms cap bounds the
//    latency cost at +2 ms over the loosened 6 ms). p95, not the
//    mean/EWMA: the target must cover the tail that tears, and a
//    mean-derived target re-tears on every above-average picture.
//    The derived value only ever raises the adaptive walk's level
//    (max(level, derived)): a late flip still loosens to 6 ms, and
//    if the walk is above the derived value the walk wins. It
//    quantises to 0.5 ms so the camera-lock anchor is not shifted
//    by distribution noise every second. Genlock keeps its 4/6 ms
//    semantics: the derived raise does not apply while it is on,
//    as Slack Floor steps below 4 ms pause under it. It also does
//    not apply in TEAR front-buffer mode (run 25): flown there
//    with Camera Lock on, Span Target ON worsened the tearing.
//    That flight predates the cam-lock anchor-shift sign fix
//    (display/cam_lock.hpp: a target raise phased strip 0 later
//    by the raise instead of earlier), which may have caused the
//    worsening; the guard stays until front mode is re-measured
//    with the fix, and Front Phase below is the front-mode knob.
//    Gated mode keeps Span Target.
//
// 3. Front Phase (DISPLAY > ADVANCED, default OFF = today): in
//    TEAR front-buffer mode, raise the beam target by a fixed
//    offset so strip 0 phases earlier against the beam and the
//    pic margin centres near 0. The offset is the measured
//    margin offset, not a model: flown front-buffer at 1080p
//    (ga2bb9ec6), margin p50 ranged -0.1..-5.0 ms across windows,
//    typically -2.5..-3.5 ms, span 9.7-12.2 ms - so +3.0 ms of
//    target (strip 0 ready 3 ms earlier, whole picture decoded
//    3 ms earlier against the same beam reach) centres the
//    typical window. The screen-lock line logs margin p50 /
//    severe / pacing sd / degraded duty with the toggle state,
//    so the A/B proves or refutes the 3 ms on the next flight;
//    it is not re-derived live from the margin distribution
//    (a live loop on margin would chase burst noise - severe
//    tears cluster 12-25 in burst windows, 0-6 typical).
//    Front mode only: gated/OFF targets are untouched, and
//    genlock keeps its 4/6 ms semantics (the offset does not
//    apply under it, as the span raise does not). Camera Lock
//    reads the raised beam target, so its anchor shifts by the
//    offset through the existing target-moved path.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace display {

// A tear this deep or deeper is severe (see header). Structural
// margins at 1080p span 10-11.6 ms and target 6 ms measured
// p50 -2.5..-4.3 ms; -8 ms is roughly twice that depth, about
// half a refresh past the boundary.
inline constexpr double kSevereTearMarginUs = -8000;

// Span-derived target: clamp(span_p95 - allowance, base, cap).
inline constexpr double kSpanTargetAllowanceUs = 4000;
inline constexpr double kSpanTargetMinUs = 4000;
inline constexpr double kSpanTargetMaxUs = 8000;
inline constexpr double kSpanTargetStepUs = 500;
// Samples before the p95 means anything (~2 s at 60 fps).
inline constexpr size_t kSpanTargetMinSamples = 120;

// One picture's adopt margin, classified. Clean: the last strip
// beat the beam. Structural: negative but shallow - bookkeeping
// at this span, logged, never trips. Severe: deep enough to be a
// visible, link-driven tear - the degraded budget counts these.
enum class TearClass { Clean, Structural, Severe };
inline TearClass classify_tear(double margin_us) {
    if (margin_us >= 0) return TearClass::Clean;
    if (margin_us <= kSevereTearMarginUs) return TearClass::Severe;
    return TearClass::Structural;
}

// A degraded-mode bad second: severe tears or refused pictures
// over budget. Structural tears are not an input - at 60/s they
// still do not make a bad second. Budgets are the old ones
// (torn > 2, refused > 1), now applied to the severe count.
inline bool degraded_bad_second(unsigned severe_torn, unsigned refused) {
    return severe_torn > 2 || refused > 1;
}

// The span distribution: the last ~10 s of span samples (the same
// window shape as the Slack Floor p01 samples). Implausible
// samples (0, or a whole refresh and more - a stall, not a span)
// are dropped, as SpanTracker drops them. Not thread-safe: the
// screen guards it with its own mutex (decoder thread writes,
// run thread reads the p95).
class SpanDistribution {
  public:
    void add(double span_us) {
        if (span_us <= 0 || span_us >= 16667) return;
        samples_.push_back(span_us);
        while (samples_.size() > 600) samples_.pop_front();
    }
    void reset() { samples_.clear(); }
    size_t size() const { return samples_.size(); }
    // The p95, same index convention as the screen lock's log
    // percentiles (sorted[size_t(q * (n - 1))]). -1 until enough
    // samples: a target derived from a handful of pictures is
    // noise, and the walk's level runs meanwhile.
    double p95_us() const {
        if (samples_.size() < kSpanTargetMinSamples) return -1;
        std::vector<double> sorted(samples_.begin(), samples_.end());
        const size_t i = size_t(0.95 * double(sorted.size() - 1));
        std::nth_element(sorted.begin(), sorted.begin() + i, sorted.end());
        return sorted[i];
    }

  private:
    std::deque<double> samples_;
};

// The derived target for a span p95, quantised to 0.5 ms.
// -1 with no usable p95 (the walk's level stands).
inline double span_derived_target_us(double span_p95_us) {
    if (span_p95_us < 0) return -1;
    const double raw = std::clamp(span_p95_us - kSpanTargetAllowanceUs,
                                  kSpanTargetMinUs, kSpanTargetMaxUs);
    return std::round(raw / kSpanTargetStepUs) * kSpanTargetStepUs;
}

// Front Phase offset (header point 3): the measured typical
// margin offset, +3.0 ms of beam target in TEAR front mode.
inline constexpr double kFrontPhaseOffsetUs = 3000;

// The live beam target: the walk's level, raised to the span-
// derived value only while Span Target is on, genlock is off and
// the mode is not TEAR front-buffer; plus the Front Phase offset
// only in TEAR front mode with Front Phase on and genlock off.
// Both toggles off (the defaults) is the level exactly - today's
// behaviour, in every mode.
inline double effective_beam_target_us(double level_us, bool span_target_on,
                                       bool genlock_on, double span_p95_us,
                                       bool front_tear = false,
                                       bool front_phase_on = false) {
    double target = level_us;
    if (span_target_on && !genlock_on && !front_tear) {
        const double derived = span_derived_target_us(span_p95_us);
        if (derived >= 0) target = std::max(target, derived);
    }
    if (front_tear && front_phase_on && !genlock_on)
        target += kFrontPhaseOffsetUs;
    return target;
}

}  // namespace display
