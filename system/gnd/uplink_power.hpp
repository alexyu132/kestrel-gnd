#pragma once
// Our radio's own TX power (the uplink: the air unit hears the ground on it),
// the same rule on every receiver: the level the air unit is given, its top
// for AUTO, held armed or not - as stock holds it (no stock receiver lowers
// its own power in the air unit's standby).
//
// The dBm for each level is the board's: kUplinkLevelsFile, read-only in its
// fpvOS image (each board directory's rootfs-overlay): "mW:dBm" pairs, one per
// fixed level, separated by commas or white space, "#" to the end of a line a
// comment - e.g. the P1 ground units'
//   25:14,100:20,150:22,200:23,316:23,400:23,500:23
// An AUTO level (N + 1) takes N's. A level the list leaves out takes the
// highest listed under it (the lowest listed, under them all), so it never
// runs above the board's list. Without the file: kArPwrLevels' own dBm,
// stock's Ascent table (map_pwr_dbm_485 in ar_ldy_gnd 18.21.10: 3 dB under
// each label).
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

#include "system/air/power.hpp"

namespace gnd {

constexpr const char* kUplinkLevelsFile = "/usr/share/kestrel/tx-power-levels";
constexpr int kUplinkMinDbm = 5, kUplinkMaxDbm = 30;

// The dBm for each kArPwrLevels row.
struct UplinkLevels {
    int dbm[kArPwrCount];
    bool from_board = false;   // a board list, not the built-in table
};

inline UplinkLevels uplink_builtin() {
    UplinkLevels u{};
    for (int i = 0; i < kArPwrCount; i++) u.dbm[i] = kArPwrLevels[i].dbm;
    return u;
}

// The board's list. Entries it cannot take (not "mW:dBm", a level kArPwrLevels
// has not, an AUTO one, a dBm outside 5-30) are named in *bad and skipped; a
// list with none it takes is the built-in table.
inline UplinkLevels uplink_parse(const std::string& text, std::string* bad = nullptr) {
    int given[kArPwrCount];
    for (int& g : given) g = -1;
    bool any = false;
    size_t at = 0;
    while (at < text.size()) {
        if (text[at] == '#') {                       // a comment: to the end of its line
            const size_t eol = text.find('\n', at);
            at = eol == std::string::npos ? text.size() : eol + 1;
            continue;
        }
        const size_t end = text.find_first_of(", \t\r\n#", at);
        const std::string item = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? text.size() : text[end] == '#' ? end : end + 1;
        if (item.empty()) continue;
        char* rest = nullptr;
        const long mw = std::strtol(item.c_str(), &rest, 10);
        long dbm = -1;
        if (rest && *rest == ':') {
            char* tail = nullptr;
            dbm = std::strtol(rest + 1, &tail, 10);
            if (tail == rest + 1 || *tail) dbm = -1;
        }
        int row = -1;
        for (int i = 0; i < kArPwrCount; i++)
            if (kArPwrLevels[i].mw == mw && !kArPwrLevels[i].automode) row = i;
        if (row < 0 || dbm < kUplinkMinDbm || dbm > kUplinkMaxDbm) {
            if (bad) { if (!bad->empty()) *bad += ' '; *bad += item; }
            continue;
        }
        given[row] = (int)dbm;
        any = true;
    }
    if (!any) return uplink_builtin();
    UplinkLevels u{};
    u.from_board = true;
    for (int i = 0; i < kArPwrCount; i++) {
        // The fixed level this row is (AUTO: N's), then the highest listed at
        // or under it, else the lowest listed.
        const int mw = kArPwrLevels[i].automode ? kArPwrLevels[i].mw - 1 : kArPwrLevels[i].mw;
        int best = -1, best_mw = -1, low = -1, low_mw = 1 << 30;
        for (int j = 0; j < kArPwrCount; j++) {
            if (given[j] < 0) continue;
            const int m = kArPwrLevels[j].mw;
            if (m <= mw && m > best_mw) { best = given[j]; best_mw = m; }
            if (m < low_mw) { low = given[j]; low_mw = m; }
        }
        u.dbm[i] = best >= 0 ? best : low;
    }
    return u;
}

// The board's list from its file, said in the log; the built-in table without it.
inline UplinkLevels uplink_load(const char* path = kUplinkLevelsFile) {
    std::ifstream f(path);
    if (!f) {
        std::printf("uplink: no %s - stock's Ascent table\n", path);
        return uplink_builtin();
    }
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::string bad;
    const UplinkLevels u = uplink_parse(text, &bad);
    if (!bad.empty()) std::printf("uplink: %s: skipped %s\n", path, bad.c_str());
    std::printf("uplink: %s levels from %s\n", u.from_board ? "the board's" : "stock's Ascent", path);
    return u;
}

// Our radio's power for a TX power (stock's encoding: N, or N + 1 for AUTO up to N).
inline int uplink_dbm(const UplinkLevels& u, int mw) {
    return u.dbm[ar_pwr_index(mw)];
}

}  // namespace gnd
