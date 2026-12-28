#include <doctest/doctest.h>

#include "format.hpp"

// LV_SYMBOL_OK ("\xEF\x80\x8C", U+F00C) without pulling LVGL into the core tests.
#define LV_SYMBOL_OK_TEXT "\xEF\x80\x8C"

using namespace station;

TEST_CASE("weights and deltas")
{
    CHECK(fmt_grams(984.04) == "984 g");
    CHECK(fmt_grams(984.04, 1) == "984.0 g");
    CHECK(fmt_grams(std::nullopt) == "--");
    CHECK(fmt_delta(349.3) == "+349 g");
    CHECK(fmt_delta(-12.6) == "-13 g");
    CHECK(fmt_delta(-0.2) == "+0 g");
    CHECK(fmt_percent(70.1) == "70%");
    CHECK(fmt_percent(99.6) == "100%");
    CHECK(fmt_percent(0.4) == "<1%");
    CHECK(fmt_percent(0) == "0%");
    CHECK(fmt_percent(130) == "100%");
    using Weight = std::pair<std::string, std::string>;
    CHECK(compact_weight(852.2) == Weight{"852", "g"});
    CHECK(compact_weight(999.4) == Weight{"999", "g"});
    CHECK(compact_weight(999.6) == Weight{"1.0", "kg"});
    CHECK(compact_weight(1260) == Weight{"1.3", "kg"});
    CHECK(compact_weight(12400) == Weight{"12", "kg"});
    CHECK(compact_weight(-3) == Weight{"0", "g"});
    CHECK(fmt_number(-0.04, 1) == "0.0");
}

TEST_CASE("labels")
{
    CHECK(scale_status_label("stable") == "Ready");
    CHECK(scale_status_label("zero") == "Empty");
    CHECK(scale_status_label("motion") == "Settling");
    CHECK(scale_status_label("under") == "Re-zero");
    CHECK(scale_status_label("rezero") == "Re-zero");
    CHECK(scale_status_label("over") == "Overload");
    CHECK(scale_status_label("fault") == "Error");
    CHECK(scale_status_label("calibrate") == "Error");
    CHECK(scale_status_label("absent") == "Off");
    CHECK(print_state_label("printing", 0.424) == "Printing 42%");
    CHECK(print_state_label("complete", 1.0) == "Complete");
    CHECK(print_state_label("", std::nullopt) == "Unknown");
    CHECK(action_label("weigh_load") == "Weigh + Load");
    CHECK(action_label("assign_lane") == "Assign lane");
    CHECK(action_label("new_thing") == "New thing");
    CHECK(join({"Kilo", "Yankee"}, ", ") == "Kilo, Yankee");
    CHECK(join({}, ", ").empty());
}

TEST_CASE("ISO timestamps")
{
    CHECK(parse_iso_utc("1970-01-01T00:00:00Z") == 0);
    CHECK(parse_iso_utc("2026-10-13T21:00:00Z") == 1791925200);
    CHECK(parse_iso_utc("2026-10-13T21:00:00.123+00:00") == 1791925200);
    CHECK(parse_iso_utc("2026-10-13T23:00:00+02:00") == 1791925200);
    CHECK(parse_iso_utc("2026-10-13 21:00:00") == 1791925200);
    CHECK_FALSE(parse_iso_utc("yesterday"));
    CHECK_FALSE(parse_iso_utc("2026-13-01T00:00:00Z"));
    CHECK_FALSE(parse_iso_utc("2026-10-13T21:00:00X"));
    CHECK(local_time_of_day("2026-10-13T21:00:00Z").size() == 8);
    CHECK(local_time_of_day("nope").empty());
    CHECK(local_date("2026-10-01T12:00:00Z").size() == 10);
    CHECK(local_date("2026-10-01T12:00:00Z").rfind("2026-", 0) == 0);
    CHECK(local_date("").empty());
}

TEST_CASE("month-day dates and filament lengths")
{
    std::tm when{};
    when.tm_year = 2026 - 1900;
    when.tm_mon = 10;
    when.tm_mday = 4;
    when.tm_hour = 9;
    when.tm_min = 5;
    CHECK(fmt_month_day(when, false) == "Nov 4, 2026");
    CHECK(fmt_month_day(when, true) == "Nov 4, 09:05");
    CHECK(local_month_day("2026-11-14T12:00:00Z", false).rfind("Nov 14, 2026", 0) == 0);
    CHECK(local_month_day("never", true).empty());
    CHECK(fmt_length(8456) == "8.5 m");
    CHECK(fmt_length(205300) == "205 m");
    CHECK(fmt_length(1234567) == "1.2 km");
}

TEST_CASE("display text fits the built-in fonts")
{
    CHECK(display_text("PolyLite\xE2\x84\xA2\xC2\xA0" "ABS Yellow") == "PolyLite ABS Yellow");
    CHECK(display_text("Prusament\xC2\xAE PETG") == "Prusament PETG");
    CHECK(display_text("Cr\xC3\xA8me Br\xC3\xBBl\xC3\xA9" "e") == "Creme Brulee");
    CHECK(display_text("Stra\xC3\x9F" "e \xE2\x80\x93 \xE2\x80\x9Cmatte\xE2\x80\x9D \xE2\x80\x99s") ==
          "Strasse - \"matte\" 's");
    CHECK(display_text("wait\xE2\x80\xA6") == "wait...");
    CHECK(display_text("60\xC2\xB0" "C \xE2\x80\xA2 ok") == "60\xC2\xB0" "C \xE2\x80\xA2 ok");
    CHECK(display_text(LV_SYMBOL_OK_TEXT " done") == LV_SYMBOL_OK_TEXT " done");
    CHECK(display_text("\xE6\xBC\xA2\xF0\x9F\x99\x82!") == "?" "?!");
    CHECK(display_text("bad\xC3(\xFF") == "bad?(?");
    CHECK(display_text("tab\there\nline") == "tab here\nline");
    CHECK(display_text("") == "");
}

TEST_CASE("colors")
{
    CHECK(parse_hex_color("#FFFFFF", 0) == 0xFFFFFF);
    CHECK(parse_hex_color("1e5aa8", 0) == 0x1E5AA8);
    CHECK(parse_hex_color("#12", 7) == 7);
    CHECK(parse_hex_color("#GG0000", 7) == 7);
    CHECK(luminance(0xFFFFFF) == 255);
    CHECK(luminance(0x000000) == 0);
    CHECK(luminance(0x1A1A1A) < 60);
}
