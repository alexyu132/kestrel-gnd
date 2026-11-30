#include "bsp/bsp.hpp"
namespace bsp {
// Native Linux owns the panel, backlight and ADC keypad (evdev).
// LED and RF wiring must not inherit Ascent VRX hardware paths.
// The backlight is the VR04 HD's PWM one (fpvOS p1-goggle, levels 0-10). The
// same runtime runs the VR04 HD Pro and the Nano VRX (fpvOS p1-gnd), which
// have none: the node is absent there, so DISPLAY > Brightness stays read-only.
static const Board kP1Goggle = {
    "p1goggle", {{"", 0, 1}, 0, 0, nullptr, 0}, {{"", 0, 1}, 0},
    {{"", 0, 1}, 1, 0, 1}, "", {""}, "/sys/class/backlight/backlight"};
const Board &p1_goggle() { return kP1Goggle; }
} // namespace bsp
