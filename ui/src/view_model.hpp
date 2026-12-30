#pragma once
// Pure view logic for the station screen: mark colours on filament fills and the one-line
// connection summary in the side rail. No LVGL, so it is unit tested.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "model.hpp"

namespace station {

inline constexpr std::uint32_t kMarkLight = 0xFFFFFF;
inline constexpr std::uint32_t kMarkDark = 0x14171C;

// WCAG relative luminance (0..1) and contrast ratio (1..21).
double relative_luminance(std::uint32_t rgb);
double contrast_ratio(std::uint32_t a, std::uint32_t b);
// White or near-black, whichever has the higher worst-case contrast over every fill colour.
std::uint32_t mark_color(const std::vector<std::uint32_t>& fills);
// "#RRGGBB" strings to colours; invalid entries are skipped.
std::vector<std::uint32_t> parse_colors(const std::vector<std::string>& hexes);

// Remaining share (0-100) of the selected spool when Spoolman knows its initial weight.
std::optional<double> spool_remaining_pct(const SpoolInfo& spool);

struct ScaleReadout {
    enum class Level { Neutral, Ok, Warn };
    std::optional<double> gross_g;
    std::optional<double> tare_g;
    std::optional<double> filament_g;
    std::string status;
    Level level = Level::Neutral;
};
ScaleReadout scale_readout(const State& state, bool online);

// A lane or AMS slot holding a spool, for the spool popover and card.
struct SpoolPlace {
    std::string printer_key;
    std::string printer;
    std::string lane;
    std::string tool;
    std::string nozzle;
    std::string nozzle_detail;
    bool in_tool = false;
};
// Lanes holding the spool, in printer order.
std::vector<SpoolPlace> spool_lanes(const State& state, int spool_id);
// Printers (by label) that have the spool as next spool.
std::vector<std::string> spool_armed(const State& state, int spool_id);
// "Kestrel lane2 * T1", with the short nozzle on a Bambu slot: "H3C 3H-5 * T5 0.6 HF".
std::string place_text(const SpoolPlace& place);
// "220 deg C * bed 60 deg C"; empty when Spoolman has neither.
std::string print_temps(const SpoolInfo& spool);

struct SpoolFact {
    std::string label;
    std::string value;
    bool warn = false;
};
// The spool card's details in order of interest; facts Spoolman doesn't know are left out.
std::vector<SpoolFact> spool_facts(const SpoolInfo& spool, const std::vector<SpoolPlace>& lanes,
                                   const std::vector<std::string>& armed);

struct HealthSummary {
    enum class Level { Ok, Note, Warn, Error };
    Level level = Level::Ok;
    std::string text;
};
// "All OK", or the most serious problem first ("Yankee offline"), plus "+N" for the rest.
HealthSummary summarize_health(const State& state, bool online);

}  // namespace station
