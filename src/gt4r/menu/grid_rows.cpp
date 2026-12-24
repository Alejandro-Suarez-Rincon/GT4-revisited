#include "gt4r/menu/grid_rows.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace gt4r::menu {

namespace {

constexpr int kRows = 6;                     // the layout's
constexpr float kBelow = 480;                // under the screen
constexpr double kSlide = 0.25, kLate = 0.03; // a row's way in, each after the one above it (seconds)

std::shared_ptr<LiveWidget> row_of(const LiveWidget& page, int k) { return page.child("Grid" + std::to_string(k)); }

void place(LiveWidget& row, const char* what, float now, float v) {
    if (now != v) row.set_property(what, script::Value::number(v));
}

} // namespace

void add_grid_rows(LiveWidget& project, QuickWork& work) {
    const int cars = int(work.rows.size());
    if (cars <= kRows) return;
    const std::shared_ptr<LiveWidget> page = project.child("ArcadeRoot"), last = page ? row_of(*page, kRows) : nullptr;
    if (!last || !last->data.rect("geometry")) {
        const s32 mine = work.get("playerGridNumber");
        if (mine >= kRows && mine < cars) work.rows[size_t(kRows - 1)] = work.rows[size_t(mine)], work.set("playerGridNumber", kRows - 1);
        work.rows.resize(size_t(kRows)), work.set("numberOfEntries", kRows);
        return;
    }
    // (before the widget after the rows: the layout's order of drawing)
    const auto at = std::find(page->children.begin(), page->children.end(), last);
    const std::shared_ptr<LiveWidget> after = at + 1 != page->children.end() ? *(at + 1) : nullptr;
    for (int k = kRows + 1; k <= cars; ++k) {
        const std::shared_ptr<LiveWidget> row = last->copy();
        row->name = "Grid" + std::to_string(k);
        row->set_property("name", script::Value::string(row->name));
        row->set_property("y", script::Value::number(kBelow));
        if (const std::shared_ptr<LiveWidget> number = row->child("GridNumber")) {
            number->set_property("text", script::Value::string(std::to_string(k)));
            if (k > 9) // (two digits in the column's width)
                for (const char* scale : {"scale_x", "scale_y"}) number->set_property(scale, script::Value::number(number->data.number(scale, 1) * 0.75f));
        }
        page->append(row, after.get());
    }
}

void turn_grid_rows(Runtime& rt, double seconds) {
    for (const std::shared_ptr<LiveWidget>& page : rt.open_pages()) {
        if (page->name != "ArcadeRoot" || !row_of(*page, kRows + 1)) continue;
        int cars = kRows + 1;
        while (row_of(*page, cars + 1)) ++cars;
        const int turns = (cars + kRows - 1) / kRows;
        const double wait = turns > 2 ? kGridTurnShort : kGridTurn, since = std::fmod(seconds, wait);
        const int turn = int(seconds / wait) % turns;
        // The rows stand under the columns' titles (ColumnBack), one under the other.
        const std::shared_ptr<LiveWidget> titles = page->child("ColumnBack");
        const std::optional<Rect> top = titles ? titles->data.rect("geometry") : std::nullopt;
        for (int k = 1; k <= cars; ++k) {
            const std::shared_ptr<LiveWidget> row = row_of(*page, k);
            const std::optional<Rect> r = row->data.rect("geometry");
            if (!r || !top) continue;
            const int line = (k - 1) % kRows;
            const bool shown = (k - 1) / kRows == turn;
            // (the page's opening slides its rows in itself)
            const double left = seconds < wait ? 0 : std::clamp(1 - (since - kLate * line) / kSlide, 0.0, 1.0);
            place(*row, "y", r->y, shown ? top->y + top->h + r->h * float(line) : kBelow);
            place(*row, "x", r->x, top->x + (shown ? 640.0f * float(left * left) : 0.0f));
        }
    }
}

} // namespace gt4r::menu
