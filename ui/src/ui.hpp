#pragma once
// Widgets and screens of the touch UI. Each class has its own source file.

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "lvgl.h"
#include "model.hpp"
#include "theme.hpp"

namespace station {

class App;

enum class ScreenId { Main, Printers, Log, Settings };

namespace layout {
inline constexpr int kWidth = 800;
inline constexpr int kHeight = 480;
inline constexpr int kRailW = 72;
inline constexpr int kContentX = kRailW;
inline constexpr int kContentW = kWidth - kRailW;
inline constexpr int kBannerH = 56;
inline constexpr int kBodyH = kHeight - kBannerH;
inline constexpr int kPad = 8;
inline constexpr int kMargin = 16;
}  // namespace layout

namespace ui {

enum class ButtonStyle { Normal, Primary, Danger, Segment, Ghost };

lv_obj_t* container(lv_obj_t* parent);
lv_obj_t* panel(lv_obj_t* parent, Theme& theme);
lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const std::string& text = std::string());
lv_obj_t* button(lv_obj_t* parent, Theme& theme, const std::string& text, ButtonStyle style = ButtonStyle::Normal,
                 const lv_font_t* font = nullptr);
lv_obj_t* button_label(lv_obj_t* button);
lv_obj_t* dot(lv_obj_t* parent, int size, lv_color_t color);
lv_obj_t* chip(lv_obj_t* parent, Theme& theme, const std::string& text, lv_color_t color);
void set_chip(lv_obj_t* chip, const std::string& text, lv_color_t color);
// A filled flag label such as LOW or SIZE: `text` on `fill`, outlined in `outline` (the tile's mark colour).
void set_flag_pill(lv_obj_t* label, const std::string& text, lv_color_t fill, lv_color_t outline);
void on_click(lv_obj_t* obj, std::function<void()> callback);
void set_text(lv_obj_t* label, const std::string& text);
void set_hidden(lv_obj_t* obj, bool hidden);
void set_disabled(lv_obj_t* obj, bool disabled);
void set_checked(lv_obj_t* obj, bool checked);
// Full-screen dimmer on `layer` with a centered dialog panel; returns the panel.
lv_obj_t* modal(lv_obj_t* layer, Theme& theme, int width, int height, lv_obj_t** dimmer);
lv_color_t swatch_color(const std::string& hex, Theme& theme);
// Fills `obj` with one colour, or a diagonal gradient through several (kept in `grad`, which must
// outlive the style); a fill too close to `backdrop` gets a thin edge. Returns the white or
// near-black mark colour that reads best on it.
lv_color_t fill(lv_obj_t* obj, const std::vector<std::uint32_t>& colors, lv_grad_dsc_t& grad, Theme& theme,
                std::uint32_t backdrop);
// Remaining-filament ring: an lv_arc without knob, not clickable.
lv_obj_t* ring(lv_obj_t* parent, int size, int width);
// Shows `pct` (0-100) in `mark`, over a 30% track of the same colour; no value draws the track only.
void set_ring(lv_obj_t* ring, std::optional<double> pct, lv_color_t mark);

}  // namespace ui

struct BannerMessage {
    enum class Kind { Idle, Info, Ok, Warn, Error };
    Kind kind = Kind::Info;
    std::string text;
    std::string activity_id;
};

// A lane tile on the station screen under a point, in screen coordinates.
struct TileHit {
    std::string printer;
    std::string lane;
    lv_area_t area{};
};

// Navigation (Station, Printers, Log, Settings) and the one-line connection summary.
class SideRail {
public:
    SideRail(App& app, lv_obj_t* parent);
    void update(const State& state, bool online);
    void set_active(ScreenId screen);

private:
    struct Item {
        ScreenId screen;
        lv_obj_t* root;
        lv_obj_t* icon;
        lv_obj_t* text;
    };
    App& app_;
    std::vector<Item> items_;
    lv_obj_t* badge_ = nullptr;
    lv_obj_t* status_dot_ = nullptr;
    lv_obj_t* status_text_ = nullptr;
};

// Top box of the station screen: selected spool tile, details and the scale. Tap to type an ID.
class SpoolHero {
public:
    SpoolHero(App& app, lv_obj_t* parent, int x, int y, int w, int h);
    void update(const State& state, bool online);

private:
    App& app_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* tile_ = nullptr;
    lv_obj_t* ring_ = nullptr;
    lv_obj_t* pct_ = nullptr;
    lv_obj_t* sub_ = nullptr;
    lv_obj_t* line1_ = nullptr;
    lv_obj_t* tags_ = nullptr;
    lv_obj_t* title_ = nullptr;
    lv_obj_t* line3_ = nullptr;
    lv_obj_t* gross_ = nullptr;
    lv_obj_t* tare_ = nullptr;
    lv_obj_t* filament_ = nullptr;
    lv_obj_t* unit_ = nullptr;
    lv_obj_t* check_ = nullptr;
    lv_grad_dsc_t grad_{};
};

// A printer on the station screen: status, next spool and lanes as filled tiles. Load always
// sets the next spool on every printer, so there is no target to pick; a tile opens the spool popover.
class TargetCard {
public:
    TargetCard(App& app, lv_obj_t* parent, int x, int y, int w, int h);
    void update(const Printer& printer, bool online);
    // Owner deletes this before destroying the card: its click handler and tile gradients point into it.
    lv_obj_t* root() const { return root_; }
    std::optional<TileHit> tile_at(const lv_point_t& point) const;
    std::optional<TileHit> tile_named(const std::string& printer, const std::string& lane) const;

private:
    struct LaneTile {
        lv_obj_t* root;
        lv_obj_t* ring;
        lv_obj_t* value;
        lv_obj_t* unit;
        lv_obj_t* material;
        lv_obj_t* id;
        lv_obj_t* low;
        lv_grad_dsc_t grad;
    };
    void build_tiles(std::size_t count);

    App& app_;
    std::string key_;
    std::vector<std::string> lanes_;
    int width_ = 0;
    // Tile height; the tile content keeps its size and is centred in it.
    int tile_h_ = 0;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* dot_ = nullptr;
    lv_obj_t* name_ = nullptr;
    lv_obj_t* state_ = nullptr;
    lv_obj_t* lanes_box_ = nullptr;
    lv_obj_t* footer_ = nullptr;
    std::vector<std::unique_ptr<LaneTile>> tiles_;
};

// The station screen's printer row for three printers (or one with more than four lanes): a
// header column (name, status, next spool) beside compact tiles (ring with grams, material, #).
class CompactCard {
public:
    CompactCard(App& app, lv_obj_t* parent, int x, int y, int w, int h);
    void update(const Printer& printer, bool online);
    // Owner deletes this before destroying the card: tile gradients point into it.
    lv_obj_t* root() const { return root_; }
    std::optional<TileHit> tile_at(const lv_point_t& point) const;
    std::optional<TileHit> tile_named(const std::string& printer, const std::string& lane) const;

private:
    struct Tile {
        lv_obj_t* root;
        lv_obj_t* ring;
        lv_obj_t* value;
        lv_obj_t* line1;
        lv_obj_t* line2;
        lv_obj_t* low;
        lv_obj_t* pending;
        // Bambu slot: the hotend it feeds (T1-T9).
        lv_obj_t* tool;
        lv_grad_dsc_t grad;
    };
    void build_tiles(std::size_t count);

    App& app_;
    std::string key_;
    std::vector<std::string> lanes_;
    int width_ = 0;
    int height_ = 0;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* dot_ = nullptr;
    lv_obj_t* name_ = nullptr;
    lv_obj_t* state_ = nullptr;
    lv_obj_t* next_ = nullptr;
    lv_obj_t* lanes_box_ = nullptr;
    std::vector<std::unique_ptr<Tile>> tiles_;
};

class KeypadSheet {
public:
    explicit KeypadSheet(App& app) : app_(app) {}
    void show();
    void close();
    bool open() const { return dimmer_ != nullptr; }
    void update(const std::string& entry);

private:
    App& app_;
    lv_obj_t* dimmer_ = nullptr;
    lv_obj_t* digits_ = nullptr;
    lv_obj_t* lookup_ = nullptr;
};

// Less frequent spool actions, above the More button.
class MoreMenu {
public:
    explicit MoreMenu(App& app) : app_(app) {}
    void show(int spool_id);
    void close();
    bool open() const { return catcher_ != nullptr; }

private:
    App& app_;
    lv_obj_t* catcher_ = nullptr;
};

class ResultBanner {
public:
    ResultBanner(App& app, lv_obj_t* parent);
    void show(const BannerMessage& message);
    void refresh(const State& state);

private:
    App& app_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* icon_ = nullptr;
    lv_obj_t* text_ = nullptr;
    lv_obj_t* undo_ = nullptr;
    BannerMessage message_;
};

class PrinterCard {
public:
    PrinterCard(App& app, lv_obj_t* parent, int x, int y, int w, int h);
    void update(const Printer& printer, const Settings& settings, bool online);

private:
    // An AFC lane as a row, or a Bambu AMS slot as a grid cell filled with the spool colour.
    struct LaneRow {
        lv_obj_t* root;
        lv_obj_t* swatch;
        lv_obj_t* name;
        lv_obj_t* spool;
        lv_obj_t* material;
        lv_obj_t* weight;
        lv_obj_t* bar;
        lv_obj_t* status;
        lv_obj_t* low;
        lv_obj_t* pending;
        std::string lane;
        lv_grad_dsc_t grad;
    };
    void build_lanes(std::size_t count, bool grid);
    void update_row(LaneRow& row, const Lane& lane, bool loaded);
    void update_cell(LaneRow& row, const Lane& lane, bool loaded);
    std::string status_text(const Printer& printer, bool online, lv_color_t& color) const;

    App& app_;
    std::string key_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* dot_ = nullptr;
    lv_obj_t* name_ = nullptr;
    lv_obj_t* print_ = nullptr;
    lv_obj_t* status_ = nullptr;
    lv_obj_t* pending_ = nullptr;
    lv_obj_t* clear_ = nullptr;
    lv_obj_t* lanes_box_ = nullptr;
    // Cell gradients are referenced by LVGL styles, so rows never move once built.
    std::deque<LaneRow> lanes_;
    int width_ = 0;
    int height_ = 0;
    int cell_w_ = 0;
    bool narrow_ = false;
    bool grid_ = false;
};

class ConfirmDialog {
public:
    struct Spec {
        std::string key;
        std::string title;
        std::string message;
        std::vector<std::pair<std::string, std::string>> rows;
        std::string confirm_text = "Confirm";
        std::string cancel_text = "Cancel";
        bool danger = false;
        std::function<void()> on_confirm;
        std::function<void()> on_cancel;
    };
    explicit ConfirmDialog(App& app) : app_(app) {}
    void show(Spec spec);
    void close();
    bool open() const { return dimmer_ != nullptr; }
    const std::string& key() const { return spec_.key; }

private:
    App& app_;
    lv_obj_t* dimmer_ = nullptr;
    Spec spec_;
};

class AssignDialog {
public:
    explicit AssignDialog(App& app) : app_(app) {}
    void show(int spool_id, const std::string& printer, const std::string& lane);
    void close();
    bool open() const { return dimmer_ != nullptr; }
    void refresh(const State& state);

private:
    void build();
    void select_printer(const std::string& key);
    static void refresh_async(void* self);

    App& app_;
    lv_obj_t* dimmer_ = nullptr;
    lv_obj_t* printer_row_ = nullptr;
    lv_obj_t* lane_grid_ = nullptr;
    lv_obj_t* hint_ = nullptr;
    lv_obj_t* assign_ = nullptr;
    int spool_id_ = 0;
    std::string printer_;
    std::string lane_;
};

class CountdownOverlay {
public:
    explicit CountdownOverlay(App& app) : app_(app) {}
    void update(const State& state, bool online);
    void close();

private:
    App& app_;
    lv_obj_t* dimmer_ = nullptr;
    lv_obj_t* number_ = nullptr;
    lv_obj_t* detail_ = nullptr;
};

// A tapped lane tile's spool beside the tile: what is in it, how much is left, where, print temperatures and
// when it was last used, with More... (the spool card) and Select. An empty or untagged lane shows the lane
// only. A tap outside closes it, a tap on another tile moves it there.
class SpoolPopover {
public:
    explicit SpoolPopover(App& app) : app_(app) {}
    void show(const std::string& printer, const std::string& lane, const lv_area_t& tile);
    void close();
    bool open() const { return catcher_ != nullptr; }
    bool shows(const std::string& printer, const std::string& lane) const;
    // Spoolman's details (spool_info), or why they are missing.
    void set_details(const SpoolInfo& details);
    void set_error(const std::string& message);
    // Re-renders with the latest grams; closes when the lane no longer holds the spool.
    void refresh(const State& state);
    int spool_id() const { return spool_id_; }
    const std::optional<SpoolInfo>& details() const { return details_; }

private:
    // What the popover shows; it is rebuilt only when this changes, so a printer update never cancels a press.
    std::string render_key() const;
    void render();
    void place(int width, int height);

    App& app_;
    lv_obj_t* catcher_ = nullptr;
    lv_obj_t* card_ = nullptr;
    lv_obj_t* arrow_ = nullptr;
    lv_obj_t* highlight_ = nullptr;
    std::string printer_;
    std::string lane_;
    lv_area_t tile_{};
    int spool_id_ = 0;
    std::optional<SpoolInfo> details_;
    std::string error_;
    std::string rendered_;
    lv_grad_dsc_t grad_{};
};

// Everything Spoolman knows about a spool, a QR code to open it in Spoolman, and spool operations: Weigh full
// spool, Archive, Assign to lane and Select. Opened from the popover's More..., the top box's spool tile or the
// More menu.
class SpoolCard {
public:
    explicit SpoolCard(App& app) : app_(app) {}
    void show(int spool_id, const std::optional<SpoolInfo>& known);
    void close();
    bool open() const { return dimmer_ != nullptr; }
    void set_details(const SpoolInfo& details);
    void set_error(const std::string& message);
    void refresh(const State& state);
    int spool_id() const { return spool_id_; }
    const std::optional<SpoolInfo>& details() const { return details_; }

private:
    std::string render_key() const;
    void render();

    App& app_;
    lv_obj_t* dimmer_ = nullptr;
    lv_obj_t* dialog_ = nullptr;
    int spool_id_ = 0;
    std::optional<SpoolInfo> details_;
    std::string error_;
    std::string rendered_;
    lv_grad_dsc_t grad_{};
};

class StatusOverlay {
public:
    explicit StatusOverlay(App& app) : app_(app) {}
    void set_offline(bool offline, const std::string& text);
    void set_blank(bool blank);
    void reset();

private:
    App& app_;
    lv_obj_t* offline_ = nullptr;
    lv_obj_t* offline_text_ = nullptr;
    lv_obj_t* blank_ = nullptr;
};

class MainScreen {
public:
    MainScreen(App& app, lv_obj_t* parent);
    void update(const State& state, std::uint32_t topics, bool online);
    lv_obj_t* root() const { return root_; }
    // The lane tile under a point (the spool popover's taps), or the tile of a lane.
    std::optional<TileHit> tile_at(const lv_point_t& point) const;
    std::optional<TileHit> tile_of(const std::string& printer, const std::string& lane) const;

private:
    App& app_;
    lv_obj_t* root_ = nullptr;
    std::unique_ptr<SpoolHero> hero_;
    lv_obj_t* no_printers_ = nullptr;
    std::vector<std::unique_ptr<TargetCard>> cards_;
    std::vector<std::unique_ptr<CompactCard>> compact_;
    // Printer index shown by each card, and the layout they were built for.
    std::vector<std::size_t> shown_;
    std::string layout_key_;
    lv_obj_t* more_ = nullptr;
    // The scan action selector: value and button.
    std::vector<std::pair<std::string, lv_obj_t*>> scan_actions_;
};

class PrintersScreen {
public:
    PrintersScreen(App& app, lv_obj_t* parent);
    void update(const State& state, bool online);
    lv_obj_t* root() const { return root_; }

private:
    App& app_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* empty_ = nullptr;
    std::vector<std::unique_ptr<PrinterCard>> cards_;
};

class LogScreen {
public:
    LogScreen(App& app, lv_obj_t* parent);
    void update(const State& state, bool online);
    lv_obj_t* root() const { return root_; }

private:
    App& app_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* count_ = nullptr;
    lv_obj_t* list_ = nullptr;
    lv_obj_t* empty_ = nullptr;
};

class SettingsScreen {
public:
    SettingsScreen(App& app, lv_obj_t* parent);
    void update(const State& state, bool online);
    lv_obj_t* root() const { return root_; }

private:
    struct Segment {
        std::string key;
        std::vector<std::pair<std::string, lv_obj_t*>> options;
    };
    struct Stepper {
        std::string key;
        lv_obj_t* value;
        lv_obj_t* minus;
        lv_obj_t* plus;
    };
    lv_obj_t* row(const std::string& title, const std::string& hint);
    void add_segment(const std::string& key, const std::string& title, const std::string& hint,
                     const std::vector<std::pair<std::string, std::string>>& options);
    void add_stepper(const std::string& key, const std::string& title, const std::string& hint, double step,
                     double min, double max);

    App& app_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* list_ = nullptr;
    lv_obj_t* service_ = nullptr;
    std::vector<Segment> segments_;
    std::vector<Stepper> steppers_;
};

}  // namespace station
