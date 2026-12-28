#include <algorithm>

#include "app.hpp"
#include "format.hpp"
#include "ui.hpp"
#include "view_model.hpp"

namespace station {
namespace {

constexpr int kW = 320;
constexpr int kSpoolH = 252;
constexpr int kLaneH = 156;
constexpr int kPad = 14;
constexpr int kGap = 10;
constexpr int kEdge = 4;
constexpr int kArrow = 16;
constexpr int kButtonH = 44;
constexpr int kValueX = 104;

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

const Lane* find_lane(const Printer* printer, const std::string& name)
{
    if (printer == nullptr) return nullptr;
    for (const Lane& lane : printer->lanes) {
        if (lane.lane == name) return &lane;
    }
    return nullptr;
}

}  // namespace

void SpoolPopover::show(const std::string& printer, const std::string& lane, const lv_area_t& tile)
{
    close();
    const Lane* found = find_lane(app_.model().printer(printer), lane);
    if (found == nullptr) return;
    printer_ = printer;
    lane_ = lane;
    tile_ = tile;
    spool_id_ = found->spool_id.value_or(0);
    details_.reset();
    error_.clear();

    Theme& theme = app_.theme();
    catcher_ = ui::container(lv_layer_top());
    lv_obj_set_size(catcher_, layout::kWidth, layout::kHeight);
    ui::on_click(catcher_, [this] {
        lv_point_t point{};
        if (lv_indev_t* indev = lv_indev_active()) lv_indev_get_point(indev, &point);
        app_.popover_tap(point);
    });

    highlight_ = ui::container(catcher_);
    lv_obj_set_style_radius(highlight_, 13, 0);
    lv_obj_set_style_border_width(highlight_, 3, 0);
    lv_obj_set_style_border_color(highlight_, theme.info(), 0);
    lv_obj_set_style_shadow_width(highlight_, 18, 0);
    lv_obj_set_style_shadow_color(highlight_, theme.info(), 0);
    lv_obj_set_style_shadow_opa(highlight_, LV_OPA_50, 0);

    card_ = ui::container(catcher_);
    lv_obj_set_style_radius(card_, 16, 0);
    lv_obj_set_style_bg_color(card_, theme.surface(), 0);
    lv_obj_set_style_bg_opa(card_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card_, 1, 0);
    lv_obj_set_style_border_color(card_, theme.border(), 0);
    lv_obj_set_style_shadow_width(card_, 28, 0);
    lv_obj_set_style_shadow_opa(card_, LV_OPA_60, 0);
    lv_obj_set_style_shadow_color(card_, lv_color_black(), 0);
    // Taps on the card stay on it instead of reaching the catcher.
    lv_obj_set_clickable(card_, true);

    arrow_ = ui::container(catcher_);
    lv_obj_set_size(arrow_, kArrow, kArrow);
    lv_obj_set_style_bg_color(arrow_, theme.surface(), 0);
    lv_obj_set_style_bg_opa(arrow_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(arrow_, 1, 0);
    lv_obj_set_style_border_color(arrow_, theme.border(), 0);
    lv_obj_set_style_transform_pivot_x(arrow_, kArrow / 2, 0);
    lv_obj_set_style_transform_pivot_y(arrow_, kArrow / 2, 0);
    lv_obj_set_style_transform_rotation(arrow_, 450, 0);
    render();
}

void SpoolPopover::close()
{
    if (catcher_ != nullptr) {
        lv_obj_delete_async(catcher_);
        catcher_ = nullptr;
        card_ = nullptr;
        arrow_ = nullptr;
        highlight_ = nullptr;
    }
    spool_id_ = 0;
    printer_.clear();
    lane_.clear();
    rendered_.clear();
}

bool SpoolPopover::shows(const std::string& printer, const std::string& lane) const
{
    return open() && printer == printer_ && lane == lane_;
}

void SpoolPopover::set_details(const SpoolInfo& details)
{
    if (!open() || details.id != spool_id_) return;
    details_ = details;
    error_.clear();
    render();
}

void SpoolPopover::set_error(const std::string& message)
{
    if (!open()) return;
    error_ = message;
    render();
}

void SpoolPopover::refresh(const State& state)
{
    if (!open()) return;
    const Printer* printer = nullptr;
    for (const Printer& item : state.printers) {
        if (item.key == printer_) printer = &item;
    }
    const Lane* lane = find_lane(printer, lane_);
    if (lane == nullptr || lane->spool_id.value_or(0) != spool_id_) {
        close();
        return;
    }
    if (const auto hit = app_.tile_of(printer_, lane_)) tile_ = hit->area;
    if (render_key() != rendered_) render();
}

std::string SpoolPopover::render_key() const
{
    const Printer* printer = app_.model().printer(printer_);
    const Lane* lane = find_lane(printer, lane_);
    if (lane == nullptr) return std::string();
    const auto number = [](std::optional<double> value) { return value ? fmt_number(*value, 1) : std::string("-"); };
    std::string key = number(lane->remaining_g) + "|" + number(lane->remaining_pct) + "|" +
                      std::to_string(lane->low_stock) + std::to_string(lane->wrong_filament) +
                      std::to_string(lane->tool_loaded) + std::to_string(lane->prep) + "|" + printer->current_load +
                      "|" + lane->filament_status + "|" + lane->nozzle_detail + "|" +
                      std::to_string(app_.spool_id().value_or(0)) + "|" + std::to_string(tile_.x1) + "," +
                      std::to_string(tile_.y1) + "|" + (details_ ? std::to_string(details_->id) : error_);
    return key;
}

void SpoolPopover::render()
{
    if (card_ == nullptr) return;
    const Printer* printer = app_.model().printer(printer_);
    const Lane* lane = find_lane(printer, lane_);
    if (lane == nullptr) {
        close();
        return;
    }
    rendered_ = render_key();
    Theme& theme = app_.theme();
    lv_obj_clean(card_);
    const int inner = kW - 2 * kPad;
    const int text_x = kPad + 44 + 12;
    const int text_w = kW - text_x - kPad;

    SpoolPlace where;
    where.printer_key = printer->key;
    where.printer = printer->label();
    where.lane = lane->lane;
    where.tool = lane->map;
    where.nozzle = lane->nozzle;
    where.nozzle_detail = lane->nozzle_detail;
    where.in_tool = lane->tool_loaded || (!printer->current_load.empty() && printer->current_load == lane->lane);

    lv_obj_t* swatch = ui::container(card_);
    lv_obj_set_pos(swatch, kPad, kPad);
    lv_obj_set_size(swatch, 44, 44);
    lv_obj_set_style_radius(swatch, 10, 0);

    if (spool_id_ <= 0) {
        lv_obj_set_style_border_width(swatch, 2, 0);
        lv_obj_set_style_border_color(swatch, theme.border(), 0);
        lv_obj_set_style_bg_color(swatch, theme.surface_alt(), 0);
        lv_obj_set_style_bg_opa(swatch, static_cast<lv_opa_t>(lane->prep ? LV_OPA_COVER : LV_OPA_TRANSP), 0);
        text(card_, theme.caption(), theme.muted(), place_text(where), text_x, 10, text_w);
        text(card_, theme.medium(), theme.text(), lane->prep ? "Spool without an ID" : "Empty", text_x, 30, text_w);
        std::vector<std::string> sub;
        if (!lane->nozzle_detail.empty()) sub.push_back(lane->nozzle_detail + " nozzle");
        if (!lane->filament_status.empty()) sub.push_back(lane->filament_status);
        text(card_, theme.caption(), theme.muted(), join(sub, kDot), kPad, 70, inner);
        const auto selected = app_.spool_id();
        const int half_w = (inner - 12) / 2;
        if (selected) {
            lv_obj_t* assign = ui::button(card_, theme, "Assign #" + std::to_string(*selected) + " here",
                                          ui::ButtonStyle::Primary, theme.small());
            lv_obj_set_size(assign, half_w, kButtonH);
            lv_obj_set_pos(assign, kPad + half_w + 12, kLaneH - kPad - kButtonH);
            const std::string key = printer_;
            const std::string name = lane_;
            const int id = *selected;
            ui::on_click(assign, [this, id, key, name] { app_.assign_spool(id, key, name); });
        }
        lv_obj_t* close_button = ui::button(card_, theme, "Close", ui::ButtonStyle::Normal, theme.small());
        lv_obj_set_size(close_button, selected ? half_w : inner, kButtonH);
        lv_obj_set_pos(close_button, kPad, kLaneH - kPad - kButtonH);
        ui::on_click(close_button, [this] { close(); });
        place(kW, kLaneH);
        return;
    }

    const SpoolInfo* spool = details_ ? &*details_ : nullptr;
    std::vector<std::uint32_t> colors = parse_colors(spool ? spool->colors : lane->colors);
    if (colors.empty()) colors.push_back(theme.palette().surface_alt);
    ui::fill(swatch, colors, grad_, theme, theme.palette().surface);

    std::string head = "#" + std::to_string(spool_id_);
    if (spool && !spool->vendor.empty()) head += kDot + spool->vendor;
    text(card_, theme.caption(), theme.muted(), head, text_x, 10, text_w);
    std::string title = spool ? (spool->name.empty() ? "Unnamed filament" : spool->name)
                              : (lane->material.empty() ? "Spool #" + std::to_string(spool_id_) : lane->material);
    text(card_, theme.medium(), theme.text(), title, text_x, 30, text_w);

    lv_obj_t* sub_row = ui::container(card_);
    lv_obj_set_pos(sub_row, text_x, 54);
    lv_obj_set_size(sub_row, text_w, 20);
    lv_obj_set_flex_flow(sub_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sub_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(sub_row, 8, 0);
    std::vector<std::string> sub;
    const std::string material = spool ? spool->material : lane->material;
    if (!material.empty()) sub.push_back(material);
    if (spool && spool->diameter_mm) sub.push_back(fmt_number(*spool->diameter_mm, 2) + " mm");
    ui::label(sub_row, theme.caption(), theme.muted(), join(sub, kDot));
    if (spool && spool->rfid) ui::label(sub_row, theme.tiny(), theme.info(), "RFID");
    if (spool && spool->archived) ui::label(sub_row, theme.tiny(), theme.warn(), "ARCHIVED");

    // Grams come from the lane, so they follow a running print; the total from Spoolman.
    const bool low = lane->low_stock;
    std::string amount = lane->remaining_g ? fmt_grams(lane->remaining_g) + " left" : std::string("? left");
    if (spool && spool->initial_weight_g) amount += " of " + fmt_grams(spool->initial_weight_g);
    if (lane->remaining_pct) amount += kDot + fmt_percent(*lane->remaining_pct);
    lv_obj_t* amount_row = ui::container(card_);
    lv_obj_set_pos(amount_row, kPad, 84);
    lv_obj_set_size(amount_row, inner, 22);
    lv_obj_set_flex_flow(amount_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(amount_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(amount_row, 8, 0);
    ui::label(amount_row, theme.small(), low ? theme.warn() : theme.text(), amount);
    if (low || lane->wrong_filament) {
        lv_obj_t* flag = ui::label(amount_row, theme.tiny(), theme.text(), "");
        lv_obj_set_style_bg_opa(flag, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(flag, 6, 0);
        lv_obj_set_style_pad_hor(flag, 5, 0);
        ui::set_flag_pill(flag, lane->wrong_filament ? "SIZE" : "LOW",
                          lane->wrong_filament ? theme.error() : theme.warn(), theme.surface());
    }
    lv_obj_t* bar = ui::container(card_);
    lv_obj_set_pos(bar, kPad, 110);
    lv_obj_set_size(bar, inner, 6);
    lv_obj_set_style_radius(bar, 3, 0);
    lv_obj_set_style_bg_color(bar, theme.surface_alt(), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    const double pct = lane->remaining_pct.value_or(0.0);
    lv_obj_t* fill = ui::container(bar);
    lv_obj_set_size(fill, std::max(0, static_cast<int>(std::clamp(pct, 0.0, 100.0) / 100.0 * inner)), 6);
    lv_obj_set_style_radius(fill, 3, 0);
    lv_obj_set_style_bg_color(fill, low ? theme.warn() : theme.ok(), 0);
    lv_obj_set_style_bg_opa(fill, LV_OPA_COVER, 0);

    std::vector<std::pair<std::string, std::string>> rows;
    rows.emplace_back("In", place_text(where) + (where.in_tool ? std::string(kDot) + "in tool" : ""));
    if (spool) {
        const std::string temps = print_temps(*spool);
        rows.emplace_back("Print", temps.empty() ? "--" : temps);
        const std::string used = local_month_day(spool->last_used, true);
        rows.emplace_back("Last used", used.empty() ? "never" : used);
    } else {
        rows.emplace_back("Spoolman", error_.empty() ? "Loading..." : error_);
    }
    int y = 126;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        text(card_, theme.caption(), theme.muted(), rows[i].first, kPad, y, kValueX - kPad - 6);
        const bool failed = !spool && !error_.empty() && i == 1;
        text(card_, theme.caption(), failed ? theme.warn() : theme.text(), rows[i].second, kValueX, y,
             kW - kValueX - kPad);
        y += 22;
    }

    const int button_w = (inner - 12) / 2;
    lv_obj_t* more = ui::button(card_, theme, "More...", ui::ButtonStyle::Normal, theme.small());
    lv_obj_set_size(more, button_w, kButtonH);
    lv_obj_set_pos(more, kPad, kSpoolH - kPad - kButtonH);
    const int id = spool_id_;
    ui::on_click(more, [this, id] { app_.open_spool_card(id); });
    const bool selected = app_.spool_id() == spool_id_;
    lv_obj_t* select = ui::button(card_, theme, selected ? "Selected" : "Select", ui::ButtonStyle::Primary,
                                  theme.small());
    lv_obj_set_size(select, button_w, kButtonH);
    lv_obj_set_pos(select, kPad + button_w + 12, kSpoolH - kPad - kButtonH);
    ui::set_disabled(select, selected);
    ui::on_click(select, [this, id] { app_.select_spool(id); });
    place(kW, kSpoolH);
}

void SpoolPopover::place(int width, int height)
{
    const int cx = (tile_.x1 + tile_.x2) / 2;
    const int cy = (tile_.y1 + tile_.y2) / 2;
    enum class Side { Above, Below, Right, Left } side;
    int x = 0;
    int y = 0;
    if (tile_.y1 - kGap - height >= kEdge) {
        side = Side::Above;
        x = cx - width / 2;
        y = tile_.y1 - kGap - height;
    } else if (tile_.y2 + kGap + height <= layout::kHeight - kEdge) {
        side = Side::Below;
        x = cx - width / 2;
        y = tile_.y2 + kGap;
    } else if (tile_.x2 + kGap + width <= layout::kWidth - kEdge) {
        side = Side::Right;
        x = tile_.x2 + kGap;
        y = cy - height / 2;
    } else {
        side = Side::Left;
        x = tile_.x1 - kGap - width;
        y = cy - height / 2;
    }
    x = std::clamp(x, kEdge, layout::kWidth - kEdge - width);
    y = std::clamp(y, kEdge, layout::kHeight - kEdge - height);
    lv_obj_set_pos(card_, x, y);
    lv_obj_set_size(card_, width, height);

    lv_obj_set_pos(highlight_, tile_.x1 - 4, tile_.y1 - 4);
    lv_obj_set_size(highlight_, tile_.x2 - tile_.x1 + 9, tile_.y2 - tile_.y1 + 9);

    // A square turned 45 degrees with two borders: the point of the V faces the tile.
    const int half = kArrow / 2;
    int ax = 0;
    int ay = 0;
    lv_border_side_t borders = LV_BORDER_SIDE_NONE;
    switch (side) {
    case Side::Above:
        ax = std::clamp(cx, x + 22, x + width - 22);
        ay = y + height;
        borders = static_cast<lv_border_side_t>(LV_BORDER_SIDE_BOTTOM | LV_BORDER_SIDE_RIGHT);
        break;
    case Side::Below:
        ax = std::clamp(cx, x + 22, x + width - 22);
        ay = y;
        borders = static_cast<lv_border_side_t>(LV_BORDER_SIDE_TOP | LV_BORDER_SIDE_LEFT);
        break;
    case Side::Right:
        ax = x;
        ay = std::clamp(cy, y + 22, y + height - 22);
        borders = static_cast<lv_border_side_t>(LV_BORDER_SIDE_BOTTOM | LV_BORDER_SIDE_LEFT);
        break;
    case Side::Left:
        ax = x + width;
        ay = std::clamp(cy, y + 22, y + height - 22);
        borders = static_cast<lv_border_side_t>(LV_BORDER_SIDE_TOP | LV_BORDER_SIDE_RIGHT);
        break;
    }
    lv_obj_set_pos(arrow_, ax - half, ay - half);
    lv_obj_set_style_border_side(arrow_, borders, 0);
}

}  // namespace station
