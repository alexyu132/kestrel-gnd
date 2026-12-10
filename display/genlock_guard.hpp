#pragma once
// Fast genlock underrun guard (ground only, display/ar9311_screen.cpp).
//
// The air loop trims rate only (never steps phase), at 4 ppm/s, with
// +/-1 line (+/-875 ppm) authority, a 200 us deadband, and it disables
// itself if VBLANK writes are refused (kestrel-air src/radio/genlock.c).
// While genlock is engaged the panel trim is frozen, so nothing else
// corrects phase. The only fallback was genlock_not_holding: 3 minutes
// of non-convergence (|err| > 3 ms) before the panel lock resumes -
// and a big initial phase offset can only close at 4 ppm/s, so
// acquisition can spend ~1-2 min with pictures landing late.
//
// This guard trips in seconds, on the observables, through the same
// fallback path (genlock_fallback_ + genlock_resume_): the panel lock
// resumes from the frozen trim, and genlock stays off until the user
// toggles it off and on.
//
// Thresholds are the screen's own numbers (display/ar9311_screen.cpp):
//   - kNearUs 2500 us: the in-order near window, the code's definition
//     of "near the deadline". The commit lead (2000 us, or 1200 at the
//     Commit Lead setting's short value) sits inside it either way, and
//     slack is measured to the deadline, so the window does not move
//     with the lead. A median slack inside that window, either side
//     of the wrap (median < 2500 or > refresh - 2500), means half the pictures
//     are within 2.5 ms of missing their vblank.
//   - 3 consecutive seconds: one bad second can be a transient (storm
//     onset, link re-form); three means the phase is stuck bad. Fast
//     against the 180 s not-holding trip, slow enough not to fire on a
//     handover transient.
//   - late flips > 10 in one second: normally ~0-1/s (0.3 repeats/s at
//     the 4 ms beam target), a storm second peaks in single digits, and
//     a phase collapse puts tens per second late (the median at the
//     deadline splits the pictures across the wrap, half of them more
//     than half a refresh from the median). 10 sits above storm peaks
//     and far below collapse levels.
//
// Pure logic, fed once a second from clock_lock_tick, so it is tested
// without a display (tools/test/genlock_guard_test.cpp).
namespace display {

class GenlockGuard {
  public:
    static constexpr double kNearUs = 2500;
    static constexpr unsigned kCollapseSeconds = 3;
    static constexpr unsigned kLateFlipSpike = 10;

    // One genlock tick (once a second): the second's median slack and
    // refresh in us, and the late flips (pictures more than half a
    // refresh from the median) this second. Returns true when genlock
    // must fall back now. Reset on trip, so the state is clean if the
    // caller feeds it again after a re-engage.
    bool trip(double median_slack_us, double refresh_us, unsigned late_flips) {
        if (late_flips > kLateFlipSpike) {
            reset();
            return true;
        }
        const bool near_deadline =
            median_slack_us < kNearUs || median_slack_us > refresh_us - kNearUs;
        if (near_deadline) {
            if (++near_s_ >= kCollapseSeconds) {
                reset();
                return true;
            }
        } else {
            near_s_ = 0;
        }
        return false;
    }
    void reset() { near_s_ = 0; }

  private:
    unsigned near_s_ = 0;
};

}  // namespace display
