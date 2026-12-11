#pragma once
// The display's settings (see Setting, base/settings.hpp).

#include <string>

#include "base/settings.hpp"

namespace display::setting {

// Native Ascent HDMI profile; written only after the user confirms a trial.
inline constexpr Setting<int> ascent_screen_height{"ascent_screen_height", 1080};
inline constexpr Setting<int> ascent_screen_hz{"ascent_screen_hz", 60};
// DISPLAY > Brightness on a box with a built-in panel's backlight
// (platform/backlight.hpp), percent; 0 never set: the level fpvOS starts with.
inline constexpr Setting<int> backlight_percent{"backlight_percent", 0};

// DISPLAY > Screen Mode, the screen's own (by the ID in its EDID; "" for a
// screen with none): "WxH@Hz", unset for Auto. A mode picked in the menu is
// on trial the first time: screen_mode_try names the screen and the mode,
// and is taken back at the next start (app/main.cpp).
inline MadeSetting<std::string> screen_mode(const std::string& screen_id) {
    return {screen_id.empty() ? std::string("screen_mode") : "screen_mode_" + screen_id, ""};
}
inline constexpr Setting<std::string> screen_mode_try{"screen_mode_try", ""};
// DISPLAY > Refresh Sync, the screen's own too: 0 OFF, 1 NUDGE (was ON), 2 FOLLOW (was FREE).
inline MadeSetting<int> display_lock(const std::string& screen_id) {
    return {screen_id.empty() ? std::string("display_lock") : "display_lock_" + screen_id, 0};
}
// DISPLAY > Sync To: 1 the first slice, 2 the last. Sync Margin, ms.
inline constexpr Setting<int> display_lock_slice{"display_lock_slice", 1};
inline constexpr Setting<int> display_lock_margin_ms{"display_lock_margin_ms", 0};
// The camera's own frame period as measured, one per video mode
// ("camera_period_us_1080p100"): Screen Mode Auto trims the screen's clock
// to it (DrmDevice), straight away for a mode seen before.
inline MadeSetting<float> camera_period(int lines, int fps) {
    return {"camera_period_us_" + std::to_string(lines) + "p" + std::to_string(fps), 0.0f};
}

// The renderer: each commit this long before the vblank it is for, and a
// picture less than the slack from one waits for the next; off, a commit
// at once (the deadline commit is what Refresh Sync times).
inline constexpr Setting<int> deadline_commit{"deadline_commit", 1};
inline constexpr Setting<float> commit_margin_ms{"commit_margin_ms", 1.2f};
inline constexpr Setting<float> commit_min_slack_ms{"commit_min_slack_ms", 0.6f};
// Under VRR, pictures in halves (two commits each).
inline constexpr Setting<int> vrr_halves{"vrr_halves", 1};
// The low-latency switches (app/main.cpp): a picture up before it is all
// decoded, and pictures in halves on two planes.
inline constexpr Setting<int> early_present{"early_present", 1};
inline constexpr Setting<int> video_halves{"video_halves", 1};
// Beam racing on the AR9311 screen (display/ar9311_screen.cpp): a picture
// up from its first strip, tearing allowed. Off by default: it trades a
// visible tear for ~10 ms, and only helps at 4 strips.
// 0 off, 1 on (gated: each picture waits for its last strip to arrive in
// time), 2 tear (strip 0 flips unconditionally - the smoother mode on a
// noisy link; see round4/beam-robustness-audit.md).
inline constexpr Setting<int> beam_race{"beam_race", 0};
// Slack target on the AR9311 screen (display/ar9311_screen.cpp): how long
// before the commit deadline a picture waits, us. 7000 is the safe default
// (~0.05 repeats a second); 4000 saves ~3 ms for ~0.3 repeats a second on a
// typical link. Takes effect with Beam Racing off and Genlock off (racing
// runs at 4000 already; genlock holds 4 ms while engaged); the value is
// remembered while racing and applied when it stops.
inline constexpr Setting<int> slack_target_us{"slack_target_us", 7000};
// Genlock on the AR9311 screen (display/ar9311_screen.cpp): the camera's
// frame phase chases the panel's vblank instead of the panel chasing the
// camera (the phase error goes to the air unit once a second, the panel
// trim freezes while it is on). Off by default: it takes a minute or two
// to settle, and needs a kestrel-air air unit that says genlock=1.
inline constexpr Setting<int> genlock{"genlock", 0};
// TDD Phase (N3) on the AR9311 screen: the camera's frame phase chases the
// radio's TDD frame instead, so the last strip of a picture leaves the
// encoder just before a video slot opens (round4/n3-radio-slot-phase).
// Off by default: the camera and TDD periods are incommensurate, so the
// loop cannot hold the phase - the air unit's 5 s histogram gates turning
// it on. Needs a kestrel-air air unit that says tddphase=1. While it is
// on, genlock stands down: exactly one loop owns the camera VTS.
inline constexpr Setting<int> tdd_phase{"tdd_phase", 0};
// Fast Settle (DISPLAY > ADVANCED): the clock lock's trim-step retune
// (display/clock_lock.hpp) - gain 0.02 -> 0.06/s, slew 4/1 -> 40/2 ppm/s,
// drift cap 200 -> 500 ppm - so the panel lock settles in ~35-47 s instead
// of ~90-150 s. 0 Standard (today's values), 1 Fast. Applies live: the
// running lock picks the new gain and slew up at its next one-second
// update, no link-up needed. The settled trim swings more at Fast
// (~30-49 ppm instead of ~9 ppm); the panel may blink if it dislikes the
// faster steps, so Fast is off by default.
inline constexpr Setting<int> clock_lock_fast_settle{"clock_lock_fast_settle", 0};
// Commit Lead (DISPLAY > ADVANCED): how long before the vblank the
// AR9311 screen commits the newest picture, us (display/commit_lead.hpp).
// 2000 is today's lead and the default; 1200 commits 0.8 ms later, and
// the clock lock - which measures slack to the deadline, vblank less
// lead - re-centres the phase 0.8 ms later, so pictures wait 0.8 ms
// less once it has. The margin above the ~0.8 ms cliff (a commit inside
// it lands on the next vblank) drops from 1.2 ms to 0.4 ms, so a late
// wake can miss the vblank and repeat a refresh. Applies live: the next
// commit deadline and the next slack sample use the new lead.
inline constexpr Setting<int> commit_lead_us{"commit_lead_us", 2000};
// Slack Floor (DISPLAY > ADVANCED): the lowest beam-racing slack target
// the adaptive walk may step down to, us (display/slack_floor.hpp).
// 4000 is today's behaviour and the default - the beam target is 4 ms,
// loosening to 6 ms on a late flip and tightening back after 60 net
// clean seconds. A lower floor (3000/2500/2000) permits earned steps
// below 4 ms (net clean seconds, a p01 gate, no torn/refused pressure);
// any late flip still loosens straight to 6 ms. Beam racing only:
// whole-picture Slack Target is unchanged, and genlock still holds
// 4 ms (steps below pause while it is on). Applies live: raising the
// floor above the current target raises the target at once; lowering
// it only permits future step-downs.
inline constexpr Setting<int> slack_floor_us{"slack_floor_us", 4000};
// Span Target (DISPLAY > ADVANCED): derive the beam-racing slack
// target from the measured strip-span distribution,
// clamp(span_p95 - 4 ms, 4, 8) ms, raising the adaptive walk's level
// when the span demands it (display/span_target.hpp). 0 is today's
// behaviour and the default - the walk's 4/6 ms levels exactly. At
// 1080p span 10-11.6 ms the derived target is ~7.5-8 ms: up to
// +2 ms over the loosened 6 ms, bought back by not alternating into
// degraded whole-picture timing. Gated beam racing only: ignored
// in TEAR front-buffer mode (flown worse there), genlock keeps
// 4/6 ms. Applies live within a second either way.
inline constexpr Setting<int> span_target{"span_target", 0};
// Front Phase (DISPLAY > ADVANCED): TEAR front-buffer mode only -
// raise the beam target by 3.0 ms so strip 0 phases earlier and
// the pic margin centres near 0 (display/span_target.hpp point
// 3; offset from the flown margin p50, typically -2.5..-3.5 ms).
// 0 is today's behaviour and the default. Span Target is ignored
// in TEAR front mode either way (it worsened tearing flown
// there); gated mode keeps Span Target and ignores this. Genlock
// keeps 4/6 ms under both. Applies live within a second.
inline constexpr Setting<int> front_phase{"front_phase", 0};
// Camera Lock (DISPLAY > ADVANCED): the air unit's camera held on a
// capture-time grid this screen sends (display/cam_lock.hpp), trimming
// its frame length instead of the panel chasing it. Off by default -
// today's behaviour exactly. Needs a kestrel-air air unit that says
// camlock=1 (SC231AI only). While it holds, the panel trim freezes,
// genlock/N3 stand down (exactly one VTS owner), and Slack Floor
// steps shift the grid anchor; if the median slack is not in band by
// 15 s the panel lock resumes on its own.
inline constexpr Setting<int> cam_lock{"cam_lock", 0};
// VSync (atomic commits) or not; no display at all (benchmarks).
inline constexpr Setting<bool> vsync{"vsync", false};
inline constexpr Setting<bool> no_display{"no_display", false};
inline constexpr Setting<int> video_zpos{"video_zpos", 1};
// VRR (FreeSync over HDMI): opt-in on the goggle, where it needs fpvOS's
// kernel and a sink that declares it.
#if defined(__aarch64__) || defined(__arm__)
constexpr bool kVrrDefault = false;
#else
constexpr bool kVrrDefault = true;
#endif
inline constexpr Setting<bool> enable_vrr{"enable_vrr", kVrrDefault};

}  // namespace display::setting
