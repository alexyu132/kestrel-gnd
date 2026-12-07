// Unit test of system/gnd/uplink_power.hpp: our radio's own TX power for each
// level, from the board's list (fpvOS's tx-power-levels, in each board
// directory's rootfs-overlay) or the built-in table.
//   cmake -DKESTREL_TESTS=ON ... && ctest
#include <cstdio>
#include <string>

#include "system/gnd/uplink_power.hpp"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    using gnd::uplink_dbm;
    using gnd::uplink_parse;

    // Without a list: kArPwrLevels' own dBm, AUTO as its level.
    const gnd::UplinkLevels builtin = gnd::uplink_builtin();
    CHECK(!builtin.from_board);
    for (const auto &l : kArPwrLevels) CHECK(uplink_dbm(builtin, l.mw) == l.dbm);
    CHECK(uplink_dbm(builtin, 501) == 24);

    // The P1 ground units' list (fpvOS p1gnd / p1goggle defconfigs).
    std::string bad;
    const auto p1 = uplink_parse("25:14,100:20,150:22,200:23,316:23,400:23,500:23\n", &bad);
    CHECK(bad.empty() && p1.from_board);
    CHECK(uplink_dbm(p1, 25) == 14);
    CHECK(uplink_dbm(p1, 100) == 20);
    CHECK(uplink_dbm(p1, 150) == 22);
    CHECK(uplink_dbm(p1, 200) == 23);
    CHECK(uplink_dbm(p1, 500) == 23);
    // AUTO: its level's.
    CHECK(uplink_dbm(p1, 26) == 14);
    CHECK(uplink_dbm(p1, 101) == 20);
    CHECK(uplink_dbm(p1, 201) == 23);
    // A value no level matches: the default level's (25 mW).
    CHECK(uplink_dbm(p1, 12345) == 14);

    // The VRX Pro / Ascent VRX / SteadyDigital list is the built-in table.
    const auto table = uplink_parse("25:11,100:17,150:19,200:20,316:22,400:23,500:24", &bad);
    for (const auto &l : kArPwrLevels) CHECK(uplink_dbm(table, l.mw) == l.dbm);

    // As fpvOS ships it: comments, then the list.
    bad.clear();
    const auto shipped = uplink_parse(
        "# The receiver's own TX power for each TX Power level\n"
        "# 25:99 commented out\n"
        "25:14,100:20,150:22,200:23,316:23,400:23,500:23 # a trailing comment\n", &bad);
    CHECK(bad.empty() && shipped.from_board);
    CHECK(uplink_dbm(shipped, 25) == 14 && uplink_dbm(shipped, 200) == 23 && uplink_dbm(shipped, 500) == 23);
    const auto glued = uplink_parse("25:14#no space before it\n200:23", &bad);
    CHECK(bad.empty() && uplink_dbm(glued, 25) == 14 && uplink_dbm(glued, 200) == 23);

    // Spaces and newlines separate as commas do.
    const auto spaced = uplink_parse(" 25:14\n100:20  200:23 ", &bad);
    CHECK(bad.empty() && uplink_dbm(spaced, 200) == 23 && uplink_dbm(spaced, 100) == 20);

    // A level left out takes the highest listed under it, never more ...
    const auto partial = uplink_parse("25:14,200:23", &bad);
    CHECK(uplink_dbm(partial, 100) == 14);
    CHECK(uplink_dbm(partial, 150) == 14);
    CHECK(uplink_dbm(partial, 500) == 23);
    CHECK(uplink_dbm(partial, 501) == 23);
    // ... and one under them all, the lowest listed.
    const auto high = uplink_parse("100:20,200:23", &bad);
    CHECK(uplink_dbm(high, 25) == 20);

    // Entries it cannot take are named and skipped.
    bad.clear();
    const auto mixed = uplink_parse("25:14,101:20,300:20,100:40,200,abc,200:23", &bad);
    CHECK(bad == "101:20 300:20 100:40 200 abc");
    CHECK(mixed.from_board && uplink_dbm(mixed, 200) == 23 && uplink_dbm(mixed, 100) == 14);
    // None taken: the built-in table.
    bad.clear();
    const auto none = uplink_parse("nonsense", &bad);
    CHECK(!none.from_board && bad == "nonsense" && uplink_dbm(none, 500) == 24);
    CHECK(!uplink_parse("").from_board);

    // No file: the built-in table.
    CHECK(!gnd::uplink_load("/nonexistent/tx-power-levels").from_board);

    if (fails) { std::printf("%d failed\n", fails); return 1; }
    std::printf("uplink_power_test: ok\n");
    return 0;
}
