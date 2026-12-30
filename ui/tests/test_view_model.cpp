#include <doctest/doctest.h>

#include "view_model.hpp"

using namespace station;

TEST_CASE("mark colour picks the higher contrast over the fill")
{
    CHECK(contrast_ratio(0xFFFFFF, 0x000000) == doctest::Approx(21.0));
    CHECK(contrast_ratio(0x777777, 0x777777) == doctest::Approx(1.0));
    CHECK(mark_color({0xF2F2F2}) == kMarkDark);
    CHECK(mark_color({0xF5D90A}) == kMarkDark);
    CHECK(mark_color({0xF57C00}) == kMarkDark);
    CHECK(mark_color({0x8A8A8A}) == kMarkDark);
    CHECK(mark_color({0x202020}) == kMarkLight);
    CHECK(mark_color({0x2A5DB0}) == kMarkLight);
    CHECK(mark_color({0xD32F2F}) == kMarkLight);
    CHECK(mark_color({}) == kMarkLight);
    // Multi-colour: purple alone takes dark marks, and the light blue and yellow stops agree.
    CHECK(mark_color({0xC94CE0, 0x33B5E5, 0xF2C14E}) == kMarkDark);
    // Worst case decides: on black + white stripes near-black keeps slightly more contrast.
    CHECK(mark_color({0x000000, 0xFFFFFF}) == kMarkDark);
}

TEST_CASE("colour strings parse and skip invalid entries")
{
    const auto colors = parse_colors({"#C94CE0", "nope", "33b5e5", ""});
    REQUIRE(colors.size() == 2);
    CHECK(colors[0] == 0xC94CE0);
    CHECK(colors[1] == 0x33B5E5);
}

TEST_CASE("selected spool remaining percent")
{
    SpoolInfo spool;
    spool.remaining_g = 701;
    spool.initial_weight_g = 1000;
    CHECK(*spool_remaining_pct(spool) == doctest::Approx(70.1));
    spool.remaining_g = 1200;
    CHECK(*spool_remaining_pct(spool) == doctest::Approx(100.0));
    spool.initial_weight_g.reset();
    CHECK_FALSE(spool_remaining_pct(spool).has_value());
    spool.initial_weight_g = 1000;
    spool.found = false;
    CHECK_FALSE(spool_remaining_pct(spool).has_value());
}

TEST_CASE("the scale shows measured filament separately from the amount saved in Spoolman")
{
    State state;
    state.spool = parse_spool({{"id", 93}, {"remaining_g", 701}, {"spool_weight_g", 140}});
    state.scale = parse_scale({{"present", true}, {"status", "stable"}, {"grams", 824}, {"tare_g", 140},
                               {"net_g", 684}, {"delta_g", -17}, {"check", "ok"}});
    auto reading = scale_readout(state, true);
    CHECK(reading.gross_g == 824);
    CHECK(reading.tare_g == 140);
    CHECK(reading.filament_g == 684);
    CHECK(reading.status == "17 g below saved");
    CHECK(reading.level == ScaleReadout::Level::Ok);

    state.scale = parse_scale({{"present", true}, {"status", "stable"}, {"grams", 941.5}, {"tare_g", 140},
                               {"net_g", 801.5}, {"delta_g", 100.5}, {"check", "warn"}});
    reading = scale_readout(state, true);
    CHECK(reading.filament_g == 801.5);
    CHECK(reading.status == "100.5 g above saved");
    CHECK(reading.level == ScaleReadout::Level::Warn);

    state.spool = parse_spool({{"id", 94}, {"spool_weight_g", 160}});
    CHECK_FALSE(scale_readout(state, true).filament_g);
    state.spool = parse_spool({{"id", 95}});
    reading = scale_readout(state, true);
    CHECK(reading.gross_g == 941.5);
    CHECK_FALSE(reading.tare_g);
    CHECK_FALSE(reading.filament_g);
    CHECK(reading.status == "No tare in Spoolman");
    state.spool.reset();
    CHECK_FALSE(scale_readout(state, true).filament_g);
}

TEST_CASE("only a settled measurement can show filament, including a real zero")
{
    State state;
    state.spool = parse_spool({{"id", 93}, {"spool_weight_g", 140}});
    state.scale = parse_scale({{"present", true}, {"status", "motion"}, {"grams", 154}, {"tare_g", 140},
                               {"net_g", 14}, {"check", "ok"}});
    auto reading = scale_readout(state, true);
    CHECK(reading.gross_g == 154);
    CHECK_FALSE(reading.filament_g);
    CHECK(reading.status == "Settling");

    state.scale = parse_scale({{"present", true}, {"status", "stable"}, {"grams", 140}, {"tare_g", 140},
                               {"net_g", 0}, {"delta_g", 0}, {"check", "ok"}});
    reading = scale_readout(state, true);
    CHECK(reading.filament_g == 0);
    CHECK(reading.status == "Matches Spoolman");
    CHECK_FALSE(scale_readout(state, false).filament_g);
    CHECK_FALSE(scale_readout(state, false).gross_g);

    state.scale.grams = 124;
    state.scale.net_g = -16;
    reading = scale_readout(state, true);
    CHECK_FALSE(reading.filament_g);
    CHECK(reading.level == ScaleReadout::Level::Warn);
    state.scale = parse_scale({{"present", true}, {"status", "zero"}, {"grams", 0}});
    reading = scale_readout(state, true);
    CHECK_FALSE(reading.filament_g);
    CHECK(reading.tare_g == 140);
    CHECK(reading.status == "Scale empty");
}

namespace {

State spool_places_state()
{
    State state;
    Printer kilo;
    kilo.key = "kilo";
    kilo.name = "Kilo";
    kilo.display_name = "Kestrel";
    kilo.current_load = "lane2";
    Lane lane1;
    lane1.lane = "lane1";
    lane1.map = "T0";
    lane1.spool_id = 84;
    Lane lane2;
    lane2.lane = "lane2";
    lane2.map = "T1";
    lane2.spool_id = 84;
    kilo.lanes = {lane1, lane2};
    kilo.pending_spool = 97;
    Printer hotel;
    hotel.key = "hotel";
    hotel.name = "H3C";
    hotel.kind = "bambuddy";
    Lane slot;
    slot.lane = "3H-5";
    slot.map = "T5";
    slot.spool_id = 104;
    slot.nozzle = "0.6 HF";
    slot.nozzle_detail = "0.6 mm, hardened steel, high flow";
    slot.tool_loaded = true;
    hotel.lanes = {slot};
    hotel.pending_spool = 97;
    state.printers = {kilo, hotel};
    return state;
}

}  // namespace

TEST_CASE("where a spool is: lanes, next spool and place text")
{
    const State state = spool_places_state();
    const auto lanes = spool_lanes(state, 84);
    REQUIRE(lanes.size() == 2);
    CHECK(lanes[0].printer == "Kestrel");
    CHECK_FALSE(lanes[0].in_tool);
    CHECK(lanes[1].in_tool);
    CHECK(place_text(lanes[0]) == "Kestrel lane1 \xE2\x80\xA2 T0");
    const auto slot = spool_lanes(state, 104);
    REQUIRE(slot.size() == 1);
    CHECK(slot[0].printer_key == "hotel");
    CHECK(slot[0].in_tool);
    CHECK(place_text(slot[0]) == "H3C 3H-5 \xE2\x80\xA2 T5 0.6 HF");
    CHECK(spool_lanes(state, 7).empty());
    CHECK(spool_armed(state, 97) == std::vector<std::string>{"Kestrel", "H3C"});
    CHECK(spool_armed(state, 84).empty());
}

TEST_CASE("spool card facts in order, leaving out what Spoolman doesn't know")
{
    const State state = spool_places_state();
    SpoolInfo spool;
    spool.id = 104;
    spool.remaining_g = 88;
    spool.initial_weight_g = 1000;
    spool.low_stock = true;
    spool.used_weight_g = 912;
    spool.spool_weight_g = 250;
    spool.tare_source = "vendor";
    spool.expected_gross_g = 338;
    spool.extruder_temp = 220;
    spool.bed_temp = 60;
    spool.remaining_length_mm = 29500;
    spool.lot_nr = "B2611";
    const auto facts = spool_facts(spool, spool_lanes(state, 104), {});
    std::vector<std::string> labels;
    for (const SpoolFact& fact : facts) labels.push_back(fact.label);
    CHECK(labels == std::vector<std::string>{"In", "Remaining", "Length left", "Used", "Empty spool", "On the scale",
                                             "Print", "Nozzle", "Lot"});
    CHECK(facts[0].value == "H3C 3H-5 \xE2\x80\xA2 T5 0.6 HF \xE2\x80\xA2 in tool");
    CHECK(facts[1].value == "88 of 1000 g");
    CHECK(facts[1].warn);
    CHECK(facts[2].value == "~30 m");
    CHECK(facts[4].value == "250 g (vendor)");
    CHECK(facts[6].value == "220 \xC2\xB0" "C \xE2\x80\xA2 bed 60 \xC2\xB0" "C");
    CHECK(facts[7].value == "0.6 mm, hardened steel, high flow");

    SpoolInfo bare;
    bare.id = 97;
    const auto few = spool_facts(bare, {}, spool_armed(state, 97));
    REQUIRE(few.size() == 2);
    CHECK(few[0].label == "In");
    CHECK(few[0].value == "next spool on Kestrel, H3C");
    CHECK(few[1].label == "Empty spool");
    CHECK(few[1].value == "unknown");
    CHECK(few[1].warn);
    CHECK(print_temps(bare).empty());
}

TEST_CASE("side rail status summary")
{
    using Level = HealthSummary::Level;
    State state;
    state.health.spoolman = true;
    state.health.scanner = true;
    state.scale.present = true;
    state.scale.status = "stable";
    Printer kilo;
    kilo.name = "Kilo";
    kilo.connected = true;
    Printer yankee = kilo;
    yankee.name = "Yankee";
    yankee.display_name = "Yeti";
    state.printers = {kilo, yankee};

    CHECK(summarize_health(state, false).text == "Offline");
    auto summary = summarize_health(state, true);
    CHECK(summary.level == Level::Ok);
    CHECK(summary.text == "All OK");

    state.scale.present = false;
    summary = summarize_health(state, true);
    CHECK(summary.level == Level::Note);
    CHECK(summary.text == "Scale off");

    state.printers[1].connected = false;
    state.printers[0].afc_error = "jam";
    summary = summarize_health(state, true);
    CHECK(summary.level == Level::Error);
    CHECK(summary.text == "Yeti offline +2");

    // A printer switched off on purpose is not a problem; a Bambu error has no "AFC" in it.
    state.printers[1].off = true;
    state.printers[0].kind = "bambuddy";
    summary = summarize_health(state, true);
    CHECK(summary.level == Level::Warn);
    CHECK(summary.text == "Kilo error +1");
}
