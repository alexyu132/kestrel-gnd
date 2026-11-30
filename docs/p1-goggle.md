# P1 goggles native UI

Use the [native AR9311 build](ascent.md#build) with
`-DKESTREL_HAL=ar9311 -DKESTREL_BOARD=p1goggle`. Package the resulting build
with `tools/package_ascent.py BUILD_DIR runtime.squashfs`; fpvOS consumes it
through `KESTREL_NATIVE_IMAGE` in its `p1-goggle` profile.

The board reuses the native LVGL frontend, Wave5 decoder and atomic DRM
presenter. Linux selects the internal DSI panel and its fixed 1920×1080 mode.
The native controls factory selects the `p1-goggle-keys` evdev device by
name; it never opens Ascent keypad or beeper devices. The board device tree
maps its ADC ladder to standard navigation, record and connect keys.
The shared debouncer requires stable idle, filters transitions, and repeats
only directional keys. Enter opens/selects menus, Back exits, Record invokes
the existing recording action, and a short Bind press requests pairing when
a live radio is running.
Generic evdev and the control socket remain available.

## Brightness (VR04 HD)

DISPLAY › Brightness sets the built-in panel's Linux backlight where there is
one. The board names it (`bsp/p1_goggle.cpp`: `/sys/class/backlight/backlight`)
and `platform/backlight.hpp` drives it: 10% to 100% in steps of 10, each
written as the nearest level under the driver's `max_brightness` (on the VR04
HD's PWM backlight, 10, so one step is one level). It never writes 0, since a
dark panel cannot be put right from its own menu. OK applies the level and
saves it as `backlight_percent` in the receiver's settings file; the next start
sets it again. Until one is saved, the level is fpvOS's: its launcher writes
`KESTREL_NATIVE_BRIGHTNESS` (5 of 10) and unblanks `bl_power` before Kestrel
starts, and Kestrel shows that level as found.

The same runtime runs the VR04 HD Pro and the Nano VRX (fpvOS `p1-gnd`). The
Pro's display bridge has no backlight node and the Nano VRX is HDMI, so the
control is not offered there: Brightness stays the read-only MONITOR row, as on
the Ascent VRX and SteadyDigital.

For offline UI bring-up, use `--no-radio --show-menu` and the packaged assets.
Offline mode opens the decoder only when local playback is requested, so
menus can run without decoder firmware. Live-radio mode retains its existing
startup behavior. fpvOS owns backlight setup and service supervision.

Physical UI input has been confirmed on the goggles. With the P1-specific
Open8030 profile and host-merged factory calibration, fpvOS has also received
and decoded live video from a P1 Air. Radio loss counters were nonzero.
A recorded per-key regression, bind-button pairing, persistent settings and
longer RF stability tests remain follow-up work. Do not substitute Ascent
firmware or board calibration merely because the SoC matches.
