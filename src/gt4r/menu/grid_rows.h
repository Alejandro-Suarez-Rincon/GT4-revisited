#pragma once

// The grid of a race's own page (quick-arcade's ArcadeRoot) for a field bigger than the original's six cars (ours: Quick race's
// custom race). The page's script fills, colors, slides in and hides as many rows as MQuickWork has entries (Grid1, Grid2, ...),
// but its layout has six: the others are added, and the page shows them six at a time in turn (places 1 to 6, 7 to 12, ...).

#include "gt4r/menu/race_natives.h"
#include "gt4r/menu/runtime.h"

namespace gt4r::menu {

constexpr double kGridTurn = 4, kGridTurnShort = 2.5; // seconds each six places are shown (with more than two turns)

// Before the project's script runs: the rows past the layout's sixth, copies of it with their own numbers. A layout without the
// rows shows the first of the grid, the player's car in its last row. Nothing for a field of six or fewer.
void add_grid_rows(LiveWidget& project, QuickWork& work);

// Each picture: the six rows of the turn at `seconds` since the page opened where the layout has them, sliding in from the right
// as the page's own do; the others below the screen (the script shows and hides all of them by `visible`, under its windows).
void turn_grid_rows(Runtime& rt, double seconds);

} // namespace gt4r::menu
