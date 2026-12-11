#pragma once
// Camera Lock ground sender (display/ar9311_screen.cpp drives it once a
// second; the air loop is kestrel-air camera/camlock.c, KA_CMD_CAM_LOCK
// 0x4b). Upstream has the air loop and no sender; this is ours.
//
// The ground sends a capture-time grid on the air clock: a period (the
// panel's refresh, trim frozen while the lock holds) and an anchor, one
// capture time on it. The anchor is computed ONCE from a median pair -
// the picture whose slack was the median, its capture pts paired with
// its ready time in the screen - as
//
//     anchor = pts_median + (median_slack - target_slack)
//
// (slack over target: pictures ready too early, capture later). It is
// then re-sent unchanged every 2.5 s and shifted by exactly the target
// delta when the target moves (Slack Floor step, loosening, Commit
// Lead); it is NEVER recomputed from fresh medians, or the grid would
// chase the jitter it exists to remove. A fresh anchor is computed
// only on engage and on a ready-event change (degraded whole-picture,
// beam racing toggled, source/mode change), where the old grid's
// meaning changed with the event.
//
// Fallback guard: if the median slack is not within target +-0.5 ms by
// 15 s after engage/re-anchor (sim settle 2.5-4.3 s), the air side is
// not holding - the screen sends disable, resumes the panel lock, and
// latches fallback until the setting is toggled. Pure logic, tested
// without a display (tools/test/cam_lock_test.cpp), like
// display/slack_floor.hpp. Default OFF: never engaged, never sends.
#include <cmath>
#include <cstdint>

namespace display {

inline constexpr uint64_t kCamLockResendUs = 2500000;   // re-send the same grid
inline constexpr uint64_t kCamLockGuardUs = 15000000;   // settle by then or fall back
inline constexpr double kCamLockBandUs = 500;           // median within target +- this

struct CamLockGrid {
    bool enable = false;
    uint32_t period_q8 = 0;   // us x 256
    uint32_t anchor_low = 0;  // low 32 bits of an anchor capture time, air clock us
};

class CamLockSender {
  public:
    enum class Action { None, Send, Fallback };

    // Engage (or re-anchor after a ready-event change) from a median
    // pair. Always sends the new grid.
    Action engage(uint64_t now_us, int64_t pts_median_air_us, double median_slack_us,
                  double target_us, double period_us) {
        anchor_air_us_ = pts_median_air_us +
                         int64_t(std::llround(median_slack_us - target_us));
        period_us_ = period_us;
        target_us_ = target_us;
        engaged_ = true;
        settled_ = false;
        settle_s_ = -1;
        since_us_ = now_us;
        last_send_us_ = now_us;
        return Action::Send;
    }

    // The target moved by delta_us (floor step, loosening, Commit
    // Lead): shift the anchor by exactly that, re-send, and restart
    // the guard - the loop must re-settle on the new phase.
    Action shift(uint64_t now_us, double delta_us, double target_us, double period_us) {
        if (!engaged_) return Action::None;
        anchor_air_us_ += int64_t(std::llround(delta_us));
        period_us_ = period_us;
        target_us_ = target_us;
        settled_ = false;
        settle_s_ = -1;
        since_us_ = now_us;
        last_send_us_ = now_us;
        return Action::Send;
    }

    // Once a second with the median slack. Re-sends the same grid
    // every kCamLockResendUs (link loss / air restart recovery; the
    // air side lets go after 30 s of silence), records settle, and
    // trips the fallback guard.
    Action tick(uint64_t now_us, double median_slack_us) {
        if (!engaged_) return Action::None;
        const double err = wrap_us(median_slack_us - target_us_, period_us_);
        if (!settled_ && std::fabs(err) <= kCamLockBandUs) {
            settled_ = true;
            settle_s_ = double(now_us - since_us_) / 1e6;
        }
        if (!settled_ && now_us - since_us_ > kCamLockGuardUs) {
            engaged_ = false;
            return Action::Fallback;
        }
        if (now_us - last_send_us_ >= kCamLockResendUs) {
            last_send_us_ = now_us;
            return Action::Send;
        }
        return Action::None;
    }

    void disengage() { engaged_ = false; settled_ = false; }

    bool engaged() const { return engaged_; }
    bool settled() const { return settled_; }
    double settle_s() const { return settle_s_; }
    double target_us() const { return target_us_; }
    int64_t anchor_air_us() const { return anchor_air_us_; }

    CamLockGrid grid() const {
        CamLockGrid g;
        g.enable = engaged_;
        g.period_q8 = uint32_t(std::llround(period_us_ * 256.0));
        g.anchor_low = uint32_t(anchor_air_us_);
        return g;
    }
    static CamLockGrid disable_grid() { return CamLockGrid{}; }

    static double wrap_us(double err_us, double period_us) {
        if (period_us <= 0) return err_us;
        double e = std::fmod(err_us, period_us);
        if (e >= period_us / 2) e -= period_us;
        if (e < -period_us / 2) e += period_us;
        return e;
    }

  private:
    bool engaged_ = false;
    bool settled_ = false;
    int64_t anchor_air_us_ = 0;
    double period_us_ = 0;
    double target_us_ = 0;
    double settle_s_ = -1;
    uint64_t since_us_ = 0;
    uint64_t last_send_us_ = 0;
};

}  // namespace display
