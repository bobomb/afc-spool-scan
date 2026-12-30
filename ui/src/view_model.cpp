#include "view_model.hpp"

#include <algorithm>
#include <cmath>

#include "format.hpp"

namespace station {
namespace {

double linear(std::uint32_t channel)
{
    const double v = static_cast<double>(channel & 0xFFu) / 255.0;
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

}  // namespace

double relative_luminance(std::uint32_t rgb)
{
    return 0.2126 * linear(rgb >> 16) + 0.7152 * linear(rgb >> 8) + 0.0722 * linear(rgb);
}

double contrast_ratio(std::uint32_t a, std::uint32_t b)
{
    const double la = relative_luminance(a);
    const double lb = relative_luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

std::uint32_t mark_color(const std::vector<std::uint32_t>& fills)
{
    if (fills.empty()) {
        return kMarkLight;
    }
    double light = 21.0;
    double dark = 21.0;
    for (std::uint32_t fill : fills) {
        light = std::min(light, contrast_ratio(fill, kMarkLight));
        dark = std::min(dark, contrast_ratio(fill, kMarkDark));
    }
    return light >= dark ? kMarkLight : kMarkDark;
}

std::vector<std::uint32_t> parse_colors(const std::vector<std::string>& hexes)
{
    constexpr std::uint32_t kInvalid = 0xFF000000u;
    std::vector<std::uint32_t> out;
    for (const std::string& hex : hexes) {
        const std::uint32_t color = parse_hex_color(hex, kInvalid);
        if (color != kInvalid) out.push_back(color);
    }
    return out;
}

std::optional<double> spool_remaining_pct(const SpoolInfo& spool)
{
    if (!spool.found || !spool.remaining_g || !spool.initial_weight_g || *spool.initial_weight_g <= 0) {
        return std::nullopt;
    }
    return std::clamp(*spool.remaining_g / *spool.initial_weight_g * 100.0, 0.0, 100.0);
}

ScaleReadout scale_readout(const State& state, bool online)
{
    using Level = ScaleReadout::Level;
    const ScaleState& scale = state.scale;
    const bool selected = state.spool && state.spool->found;
    ScaleReadout out;
    if (selected) out.tare_g = state.spool->spool_weight_g;
    if (!online || !scale.present) {
        out.status = "Scale off";
        return out;
    }

    out.gross_g = scale.grams;
    if (scale.status == "zero" || (scale.stable && scale.grams && *scale.grams <= 0)) {
        out.status = "Scale empty";
    } else if (!scale.stable || !scale.grams || !selected) {
        out.status = scale_status_label(scale.status);
        if (scale.stable) out.level = Level::Ok;
        else if (scale.status != "motion") out.level = Level::Warn;
    } else if (!out.tare_g) {
        out.status = "No tare in Spoolman";
        out.level = Level::Warn;
    } else if (scale.tare_g != out.tare_g || !scale.net_g) {
        // Spool and scale updates arrive separately; don't reuse the previous spool's net.
        out.status = "Waiting for scale";
    } else if (*scale.net_g < 0) {
        out.status = "Below empty spool weight";
        out.level = Level::Warn;
    } else {
        out.filament_g = scale.net_g;
        out.level = scale.check == "warn" ? Level::Warn : Level::Ok;
        if (!scale.delta_g) {
            out.status = "Ready";
        } else if (*scale.delta_g == 0) {
            out.status = "Matches Spoolman";
        } else {
            const double diff = std::abs(*scale.delta_g);
            out.status = fmt_grams(diff, diff == std::trunc(diff) ? 0 : 1) +
                         (*scale.delta_g < 0 ? " below saved" : " above saved");
        }
    }
    return out;
}

namespace {
const char* const kDot = " \xE2\x80\xA2 ";
const char* const kDeg = "\xC2\xB0" "C";
}  // namespace

std::vector<SpoolPlace> spool_lanes(const State& state, int spool_id)
{
    std::vector<SpoolPlace> places;
    for (const Printer& printer : state.printers) {
        for (const Lane& lane : printer.lanes) {
            if (lane.spool_id != spool_id) continue;
            SpoolPlace place;
            place.printer_key = printer.key;
            place.printer = printer.label();
            place.lane = lane.lane;
            place.tool = lane.map;
            place.nozzle = lane.nozzle;
            place.nozzle_detail = lane.nozzle_detail;
            place.in_tool = lane.tool_loaded || (!printer.current_load.empty() && printer.current_load == lane.lane);
            places.push_back(std::move(place));
        }
    }
    return places;
}

std::vector<std::string> spool_armed(const State& state, int spool_id)
{
    std::vector<std::string> printers;
    for (const Printer& printer : state.printers) {
        if (printer.pending_spool == spool_id) printers.push_back(printer.label());
    }
    return printers;
}

std::string place_text(const SpoolPlace& place)
{
    std::string text = place.printer + " " + place.lane;
    if (!place.tool.empty()) text += kDot + place.tool + (place.nozzle.empty() ? "" : " " + place.nozzle);
    return text;
}

std::string print_temps(const SpoolInfo& spool)
{
    std::vector<std::string> parts;
    if (spool.extruder_temp) parts.push_back(fmt_number(*spool.extruder_temp, 0) + " " + kDeg);
    if (spool.bed_temp) parts.push_back("bed " + fmt_number(*spool.bed_temp, 0) + " " + kDeg);
    return join(parts, kDot);
}

std::vector<SpoolFact> spool_facts(const SpoolInfo& spool, const std::vector<SpoolPlace>& lanes,
                                   const std::vector<std::string>& armed)
{
    std::vector<SpoolFact> facts;
    auto add = [&facts](const std::string& label, const std::string& value, bool warn = false) {
        if (!value.empty()) facts.push_back({label, value, warn});
    };
    std::vector<std::string> in;
    for (const SpoolPlace& place : lanes) {
        in.push_back(place_text(place) + (place.in_tool ? kDot + std::string("in tool") : ""));
    }
    if (in.empty() && !armed.empty()) in.push_back("next spool on " + join(armed, ", "));
    add("In", join(in, ", "));
    add("Location", spool.location);
    if (spool.remaining_g) {
        const std::string of = spool.initial_weight_g ? " of " + fmt_grams(spool.initial_weight_g) : " g";
        add("Remaining", fmt_number(*spool.remaining_g, 0) + of, spool.low_stock);
    }
    if (spool.remaining_length_mm) add("Length left", "~" + fmt_length(*spool.remaining_length_mm));
    if (spool.used_weight_g) add("Used", fmt_grams(spool.used_weight_g));
    if (spool.spool_weight_g) {
        const std::string source = spool.tare_source == "filament" ? " (filament)"
                                   : spool.tare_source == "vendor"  ? " (vendor)"
                                                                    : "";
        add("Empty spool", fmt_grams(spool.spool_weight_g) + source);
    } else {
        add("Empty spool", "unknown", true);
    }
    if (spool.expected_gross_g) add("On the scale", "~" + fmt_grams(spool.expected_gross_g));
    add("Print", print_temps(spool));
    for (const SpoolPlace& place : lanes) {
        if (!place.nozzle_detail.empty()) {
            add("Nozzle", place.nozzle_detail);
            break;
        }
    }
    add("Last used", local_month_day(spool.last_used, true));
    add("First used", local_month_day(spool.first_used, false));
    add("Lot", spool.lot_nr);
    add("Added", local_month_day(spool.registered, false));
    return facts;
}

HealthSummary summarize_health(const State& state, bool online)
{
    using Level = HealthSummary::Level;
    if (!online) {
        return {Level::Error, "Offline"};
    }
    struct Issue {
        Level level;
        std::string text;
    };
    std::vector<Issue> issues;
    if (!state.health.spoolman) issues.push_back({Level::Error, "Spoolman down"});
    for (const Printer& printer : state.printers) {
        if (printer.off) {
            continue;
        }
        if (!printer.connected) {
            issues.push_back({Level::Error, printer.label() + " offline"});
        } else if (!printer.afc_error.empty()) {
            issues.push_back({Level::Warn, printer.label() + (printer.bambu() ? " error" : " AFC error")});
        }
    }
    if (!state.health.scanner) issues.push_back({Level::Warn, "No scanner"});
    const std::string& scale = state.scale.status;
    if (!state.scale.present) {
        issues.push_back({Level::Note, "Scale off"});
    } else if (scale == "fault" || scale == "calibrate") {
        issues.push_back({Level::Warn, "Scale fault"});
    } else if (scale == "over") {
        issues.push_back({Level::Warn, "Scale over"});
    } else if (scale == "under" || scale == "rezero") {
        issues.push_back({Level::Warn, "Re-zero scale"});
    }
    if (issues.empty()) {
        return {Level::Ok, "All OK"};
    }
    std::stable_sort(issues.begin(), issues.end(),
                     [](const Issue& a, const Issue& b) { return static_cast<int>(a.level) > static_cast<int>(b.level); });
    HealthSummary summary{issues.front().level, issues.front().text};
    if (issues.size() > 1) {
        summary.text += " +" + std::to_string(issues.size() - 1);
    }
    return summary;
}

}  // namespace station
