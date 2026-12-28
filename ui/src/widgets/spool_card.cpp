#include <algorithm>

#include "app.hpp"
#include "format.hpp"
#include "ui.hpp"
#include "view_model.hpp"

namespace station {
namespace {

constexpr int kDialogW = 700;
constexpr int kDialogH = 448;
// Content area inside the dialog's 16 px padding.
constexpr int kInnerW = kDialogW - 32;
constexpr int kLeftW = 150;
constexpr int kRing = 120;
constexpr int kQrBack = 112;
constexpr int kQr = 104;
constexpr int kRightX = 172;
constexpr int kRightW = kInnerW - kRightX;
constexpr int kFactsY = 74;
constexpr int kFactH = 44;
constexpr int kFactRows = 5;
constexpr int kOpsY = 300;
constexpr int kBottomY = 356;

const char* const kDot = "  \xE2\x80\xA2  ";

lv_obj_t* text(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const std::string& value, int x, int y,
               int w)
{
    lv_obj_t* obj = ui::label(parent, font, color, value);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, lv_font_get_line_height(font));
    lv_label_set_long_mode(obj, LV_LABEL_LONG_MODE_DOTS);
    return obj;
}

// The selected spool's live fields (weighed, loaded, archived) over Spoolman's details of the same spool.
SpoolInfo merged(const SpoolInfo& details, const State& state)
{
    SpoolInfo spool = details;
    if (state.spool && state.spool->found && state.spool->id == details.id) {
        const SpoolInfo& live = *state.spool;
        spool.remaining_g = live.remaining_g;
        spool.used_weight_g = live.used_weight_g;
        spool.spool_weight_g = live.spool_weight_g;
        spool.initial_weight_g = live.initial_weight_g;
        spool.location = live.location;
        spool.last_used = live.last_used;
        spool.archived = live.archived;
        spool.low_stock = live.low_stock;
    }
    return spool;
}

}  // namespace

void SpoolCard::show(int spool_id, const std::optional<SpoolInfo>& known)
{
    close();
    spool_id_ = spool_id;
    details_ = known && known->id == spool_id ? known : std::nullopt;
    error_.clear();
    dialog_ = ui::modal(lv_layer_top(), app_.theme(), kDialogW, kDialogH, &dimmer_);
    ui::on_click(dimmer_, [this] { close(); });
    render();
}

void SpoolCard::close()
{
    if (dimmer_ != nullptr) {
        lv_obj_delete_async(dimmer_);
        dimmer_ = nullptr;
        dialog_ = nullptr;
    }
    spool_id_ = 0;
    details_.reset();
    error_.clear();
    rendered_.clear();
}

void SpoolCard::set_details(const SpoolInfo& details)
{
    if (!open() || details.id != spool_id_) return;
    details_ = details;
    error_.clear();
    render();
}

void SpoolCard::set_error(const std::string& message)
{
    if (!open()) return;
    error_ = message;
    render();
}

void SpoolCard::refresh(const State& state)
{
    (void)state;
    if (open() && render_key() != rendered_) render();
}

std::string SpoolCard::render_key() const
{
    const State& state = app_.state();
    std::string key = std::to_string(app_.spool_id().value_or(0)) + "|" + error_ + "|";
    for (const SpoolPlace& place : spool_lanes(state, spool_id_)) {
        key += place_text(place) + (place.in_tool ? "*" : "") + ";";
    }
    key += "|" + join(spool_armed(state, spool_id_), ";") + "|";
    if (details_) {
        const SpoolInfo spool = merged(*details_, state);
        const auto number = [](std::optional<double> value) {
            return value ? fmt_number(*value, 1) : std::string("-");
        };
        key += number(spool.remaining_g) + number(spool.used_weight_g) + number(spool.spool_weight_g) +
               number(spool.initial_weight_g) + spool.location + spool.last_used + std::to_string(spool.archived) +
               std::to_string(spool.low_stock);
    }
    return key;
}

void SpoolCard::render()
{
    if (dialog_ == nullptr) return;
    rendered_ = render_key();
    Theme& theme = app_.theme();
    const State& state = app_.state();
    lv_obj_clean(dialog_);
    const std::optional<SpoolInfo> spool = details_ ? std::optional<SpoolInfo>(merged(*details_, state)) : std::nullopt;
    const int id = spool_id_;

    // Left: the spool as a tile with the grams left, and its QR code.
    lv_obj_t* tile = ui::container(dialog_);
    lv_obj_set_pos(tile, 0, 0);
    lv_obj_set_size(tile, kLeftW, kLeftW);
    lv_obj_set_style_radius(tile, 20, 0);
    std::vector<std::uint32_t> colors = spool ? parse_colors(spool->colors) : std::vector<std::uint32_t>();
    if (colors.empty()) colors.push_back(theme.palette().surface_alt);
    const lv_color_t mark = ui::fill(tile, colors, grad_, theme, theme.palette().surface);
    const auto pct = spool ? spool_remaining_pct(*spool) : std::nullopt;
    lv_obj_t* ring = ui::ring(tile, kRing, 11);
    lv_obj_center(ring);
    ui::set_ring(ring, pct, mark);
    ui::set_hidden(ring, !spool);
    lv_obj_t* center = ui::container(tile);
    lv_obj_set_size(center, kRing, kRing);
    lv_obj_center(center);
    lv_obj_set_flex_flow(center, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(center, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (spool && spool->remaining_g) {
        const auto [value, unit] = compact_weight(*spool->remaining_g);
        ui::label(center, theme.large(), mark, value);
        ui::label(center, theme.caption(), mark, unit + " left");
    } else {
        ui::label(center, theme.large(), spool ? mark : theme.muted(), "?");
        ui::label(center, theme.caption(), spool ? mark : theme.muted(), spool ? "left" : "loading");
    }
    if (spool) {
        std::string left = pct ? fmt_percent(*pct) + " left" : std::string("initial weight unknown");
        if (spool->low_stock) left = "LOW" + std::string(kDot) + left;
        lv_obj_t* line = text(dialog_, theme.caption(), spool->low_stock ? theme.warn() : theme.muted(), left, 0, 158,
                              kLeftW);
        lv_obj_set_style_text_align(line, LV_TEXT_ALIGN_CENTER, 0);
    }
    if (spool && !spool->spoolman_url.empty()) {
        lv_obj_t* back = ui::container(dialog_);
        lv_obj_set_pos(back, (kLeftW - kQrBack) / 2, 186);
        lv_obj_set_size(back, kQrBack, kQrBack);
        lv_obj_set_style_radius(back, 8, 0);
        lv_obj_set_style_bg_color(back, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(back, LV_OPA_COVER, 0);
        lv_obj_t* qr = lv_qrcode_create(back);
        lv_qrcode_set_size(qr, kQr);
        lv_qrcode_set_dark_color(qr, lv_color_black());
        lv_qrcode_set_light_color(qr, lv_color_white());
        lv_qrcode_update(qr, spool->spoolman_url.data(), static_cast<std::uint32_t>(spool->spoolman_url.size()));
        lv_obj_center(qr);
        lv_obj_t* caption = ui::label(dialog_, theme.tiny(), theme.muted(), "Scan to open in Spoolman");
        lv_obj_set_pos(caption, 0, 186 + kQrBack + 8);
        lv_obj_set_width(caption, kLeftW);
        lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    }

    // Right: what it is, then the facts and the operations.
    lv_obj_t* head = ui::container(dialog_);
    lv_obj_set_pos(head, kRightX, 0);
    lv_obj_set_size(head, kRightW - 56, 20);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(head, 8, 0);
    std::string head_text = "#" + std::to_string(id);
    if (spool && !spool->vendor.empty()) head_text += kDot + spool->vendor;
    ui::label(head, theme.caption(), theme.muted(), head_text);
    if (spool && spool->rfid) ui::label(head, theme.tiny(), theme.info(), "RFID");
    if (spool && spool->low_stock) ui::label(head, theme.tiny(), theme.warn(), "LOW");
    if (spool && spool->archived) ui::label(head, theme.tiny(), theme.warn(), "ARCHIVED");

    lv_obj_t* close_button = ui::button(dialog_, theme, LV_SYMBOL_CLOSE, ui::ButtonStyle::Ghost, theme.medium());
    lv_obj_set_size(close_button, 48, 48);
    lv_obj_set_pos(close_button, kInnerW - 48, -6);
    ui::on_click(close_button, [this] { close(); });

    std::string title;
    if (spool) title = spool->name.empty() ? "Unnamed filament" : spool->name;
    else title = error_.empty() ? "Loading from Spoolman..." : "Spoolman details unavailable";
    text(dialog_, theme.normal(), spool || error_.empty() ? theme.text() : theme.warn(), title, kRightX, 20,
         kRightW - 56);
    std::vector<std::string> sub;
    if (spool) {
        if (!spool->material.empty()) sub.push_back(spool->material);
        if (spool->diameter_mm) sub.push_back(fmt_number(*spool->diameter_mm, 2) + " mm");
        if (spool->density) sub.push_back(fmt_number(*spool->density, 2) + " g/cm3");
    } else if (!error_.empty()) {
        sub.push_back(error_);
    }
    text(dialog_, theme.caption(), theme.muted(), join(sub, kDot), kRightX, 50, kRightW);

    if (spool) {
        const std::vector<SpoolFact> facts = spool_facts(*spool, spool_lanes(state, id), spool_armed(state, id));
        const int col_w = kRightW / 2;
        for (std::size_t i = 0; i < facts.size() && i < static_cast<std::size_t>(2 * kFactRows); ++i) {
            const int x = kRightX + static_cast<int>(i % 2) * col_w;
            const int y = kFactsY + static_cast<int>(i / 2) * kFactH;
            text(dialog_, theme.tiny(), theme.muted(), facts[i].label, x, y, col_w - 12);
            text(dialog_, theme.small(), facts[i].warn ? theme.warn() : theme.text(), facts[i].value, x, y + 16,
                 col_w - 12);
        }
    }

    const int half = (kRightW - 12) / 2;
    lv_obj_t* weigh = ui::button(dialog_, theme, "Weigh full spool", ui::ButtonStyle::Normal, theme.small());
    lv_obj_set_size(weigh, half, 48);
    lv_obj_set_pos(weigh, kRightX, kOpsY);
    ui::set_disabled(weigh, !spool || spool->archived);
    ui::on_click(weigh, [this, id] { app_.weigh_full_spool(id); });
    const bool archived = spool && spool->archived;
    lv_obj_t* archive = ui::button(dialog_, theme, archived ? "Unarchive" : "Archive", ui::ButtonStyle::Normal,
                                   theme.small());
    lv_obj_set_size(archive, half, 48);
    lv_obj_set_pos(archive, kRightX + half + 12, kOpsY);
    if (!archived) lv_obj_set_style_text_color(ui::button_label(archive), theme.error(), 0);
    ui::set_disabled(archive, !spool);
    ui::on_click(archive, [this, id, archived] { app_.archive_spool(id, !archived); });

    lv_obj_t* assign = ui::button(dialog_, theme, "Assign to lane...", ui::ButtonStyle::Normal, theme.normal());
    lv_obj_set_size(assign, half, 60);
    lv_obj_set_pos(assign, kRightX, kBottomY);
    ui::set_disabled(assign, archived);
    ui::on_click(assign, [this, id] { app_.assign_spool(id); });
    const bool selected = app_.spool_id() == id;
    lv_obj_t* select = ui::button(dialog_, theme, selected ? "Selected" : "Select spool", ui::ButtonStyle::Primary,
                                  theme.normal());
    lv_obj_set_size(select, half, 60);
    lv_obj_set_pos(select, kRightX + half + 12, kBottomY);
    ui::set_disabled(select, selected);
    ui::on_click(select, [this, id] { app_.select_spool(id); });
}

}  // namespace station
