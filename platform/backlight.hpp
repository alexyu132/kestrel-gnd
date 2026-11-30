#pragma once
// A built-in panel's Linux backlight (/sys/class/backlight/<name>), for
// DISPLAY > Brightness. The board names it (bsp::Board::backlight); a box with
// none, or a node that is absent or not writable, has no backlight and the
// menu keeps its read-only HDMI row.
//
// The menu speaks percent: 10% to 100% in steps of 10, each mapped to the
// nearest level under the driver's max_brightness, steps landing on the same
// level dropped. Never 0: a dark panel cannot be put right from its menu.
#include <cstdlib>
#include <string>
#include <vector>

namespace platform {

struct BacklightLevel {
    int percent;   // what the menu shows and the settings file keeps
    int raw;       // what brightness is written
};

constexpr int kBacklightMinPercent = 10, kBacklightStepPercent = 10;

// percent -> level, in 1..max (max <= 0: 0).
inline int backlight_raw(int percent, int max) {
    if (max <= 0) return 0;
    if (percent < kBacklightMinPercent) percent = kBacklightMinPercent;
    if (percent > 100) percent = 100;
    int raw = (percent * max + 50) / 100;
    return raw < 1 ? 1 : raw > max ? max : raw;
}
// level -> percent, rounded.
inline int backlight_percent(int raw, int max) {
    if (max <= 0 || raw <= 0) return 0;
    if (raw > max) raw = max;
    return (raw * 100 + max / 2) / max;
}
// The menu's choices under `max`.
inline std::vector<BacklightLevel> backlight_levels(int max) {
    std::vector<BacklightLevel> levels;
    for (int p = kBacklightMinPercent; p <= 100 && max > 0; p += kBacklightStepPercent) {
        const int raw = backlight_raw(p, max);
        if (levels.empty() || levels.back().raw != raw) levels.push_back({backlight_percent(raw, max), raw});
    }
    return levels;
}
// The choice nearest the level `raw` (the lowest for a dark panel).
inline BacklightLevel backlight_nearest(int raw, int max) {
    const auto levels = backlight_levels(max);
    if (levels.empty()) return {0, 0};
    BacklightLevel best = levels.front();
    for (const auto& l : levels)
        if (std::abs(l.raw - raw) < std::abs(best.raw - raw)) best = l;
    return best;
}

class Backlight {
public:
    // `dir` is the class directory; "" or nullptr: none.
    explicit Backlight(const char* dir);
    bool available() const { return max_ > 0; }
    int max() const { return max_; }
    // The level as last read or written.
    int raw() const { return raw_; }
    // Reads brightness again (another writer may have moved it).
    bool refresh();
    // Writes the level for `percent` and reads it back.
    bool set_percent(int percent);
private:
    std::string dir_;
    int max_ = 0, raw_ = 0;
};

}  // namespace platform
