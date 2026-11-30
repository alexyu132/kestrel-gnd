// Unit test of platform/backlight: the menu's percent steps under a driver's
// max_brightness, and the class directory read and written, with a temp
// directory standing in for /sys/class/backlight/<name>.
#include "platform/backlight.hpp"
#undef NDEBUG
#include <cassert>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace platform;

static int read_raw(const fs::path& dir) {
    std::ifstream f(dir / "brightness"); int v = -1; f >> v; return v;
}

int main() {
    // The VR04 HD's PWM backlight: max_brightness 10, one level a step.
    auto l = backlight_levels(10);
    assert(l.size() == 10);
    for (int i = 0; i < 10; ++i) assert(l[i].raw == i + 1 && l[i].percent == 10 * (i + 1));
    // Never 0: the lowest step and anything under it is level 1.
    assert(backlight_raw(0, 10) == 1 && backlight_raw(-5, 10) == 1 && backlight_raw(10, 10) == 1);
    assert(backlight_raw(100, 10) == 10 && backlight_raw(150, 10) == 10);
    // An 8-bit driver: ten steps, each the rounded level.
    l = backlight_levels(255);
    assert(l.size() == 10 && l.front().raw == 26 && l.back().raw == 255 && l[4].raw == 128 && l[4].percent == 50);
    // Fewer levels than steps: the steps that land on one level are one choice.
    l = backlight_levels(4);
    assert(l.size() == 4);
    for (int i = 0; i < 4; ++i) assert(l[i].raw == i + 1 && l[i].percent == 25 * (i + 1));
    assert(backlight_levels(0).empty() && backlight_raw(50, 0) == 0);
    // The level shown for a level set elsewhere: the nearest choice; dark is the lowest.
    assert(backlight_nearest(5, 10).percent == 50);
    assert(backlight_nearest(0, 10).raw == 1);
    assert(backlight_nearest(200, 255).raw == 204);
    assert(backlight_percent(5, 10) == 50 && backlight_percent(0, 10) == 0 && backlight_percent(128, 255) == 50);

    char tmpl[] = "/tmp/kestrel-backlight-test-XXXXXX";
    assert(mkdtemp(tmpl));
    const fs::path dir(tmpl);
    std::ofstream(dir / "max_brightness") << "10\n";
    std::ofstream(dir / "brightness") << "5\n";
    {
        Backlight b(dir.c_str());
        assert(b.available() && b.max() == 10 && b.raw() == 5);
        assert(b.set_percent(80) && read_raw(dir) == 8 && b.raw() == 8);
        assert(b.set_percent(0) && read_raw(dir) == 1);          // never dark
        std::ofstream(dir / "brightness") << "3\n";               // another writer
        assert(b.raw() == 1 && b.refresh() && b.raw() == 3);
    }
    // None named, none there, or no max: no backlight, and nothing written.
    assert(!Backlight(nullptr).available() && !Backlight("").available());
    assert(!Backlight("/no-such-backlight").available() && !Backlight("/no-such-backlight").set_percent(50));
    std::ofstream(dir / "max_brightness") << "0\n";
    assert(!Backlight(dir.c_str()).available());
    // A node that cannot be written is not offered (not as root, which may write anyway).
    std::ofstream(dir / "max_brightness") << "10\n";
    if (geteuid() != 0) {
        chmod((dir / "brightness").c_str(), 0444);
        assert(!Backlight(dir.c_str()).available());
    }
    fs::remove_all(dir);
    return 0;
}
