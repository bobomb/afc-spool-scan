#pragma once
// Display formatting helpers (pure; unit tested).

#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace station {

std::string fmt_number(double value, int decimals);
// "984 g"; empty optional gives "--".
std::string fmt_grams(std::optional<double> grams, int decimals = 0);
// "+349 g" / "-12 g".
std::string fmt_delta(double grams);
// "70%"; values between 0 and 1 show "<1%" so a nearly empty spool never reads 0%.
std::string fmt_percent(double pct);
// Short weight for a small ring: {"852", "g"} below 1 kg, else {"1.2", "kg"} ({"12", "kg"} from 10 kg).
std::pair<std::string, std::string> compact_weight(double grams);
std::string scale_status_label(const std::string& status);
std::string print_state_label(const std::string& state, std::optional<double> progress);
std::string action_label(const std::string& action);
std::string capitalize(std::string text);
std::string join(const std::vector<std::string>& items, const std::string& separator);
// Parses "YYYY-MM-DDTHH:MM:SS[.fff][Z|+00:00]" as UTC.
std::optional<std::time_t> parse_iso_utc(const std::string& text);
// Local wall-clock "HH:MM:SS"; empty when the input is invalid.
std::string local_time_of_day(const std::string& iso_utc);
// Local calendar date "YYYY-MM-DD"; empty when the input is invalid.
std::string local_date(const std::string& iso_utc);
// "Nov 14, 2026", or with the time "Nov 14, 11:00".
std::string fmt_month_day(const std::tm& when, bool with_time);
// fmt_month_day of an ISO UTC time in local time; empty when the input is invalid.
std::string local_month_day(const std::string& iso_utc, bool with_time);
// Filament length from millimetres: "8.5 m", "205 m", "1.2 km".
std::string fmt_length(double mm);
// "#RRGGBB" -> 0xRRGGBB, or fallback.
std::uint32_t parse_hex_color(const std::string& text, std::uint32_t fallback);
// Perceived luminance 0..255 for choosing readable text on a swatch.
int luminance(std::uint32_t rgb);
// Maps UTF-8 text onto the glyphs of the built-in fonts (ASCII, U+00B0, U+2022 and
// the LVGL symbols): no-break spaces become spaces, accents are stripped, typographic
// punctuation becomes ASCII, trademark signs are dropped and anything else becomes '?'.
std::string display_text(const std::string& utf8);

}  // namespace station
