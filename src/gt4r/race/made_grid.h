#pragma once

// Start places past the course's own (ours: a field bigger than the original's six cars, Quick race's custom race). A course's
// road has the places its races use, six on most; the ones after them are made along the main driving line, by the rule GT3
// Revisited makes its bigger fields' with (the engine's sim/exact/start.cpp made_grid_slot).

#include "gt4r/formats/course/runway.h"
#include "gt4r/sim/ai/course_lines.h"

#include <optional>

namespace gt4r::race {

// The cars of the original's biggest field: a race of no more takes the course's places alone, as the program does.
constexpr int kOriginalField = 6;
// An option of a race of more cars (WorldSetup::options, so kept with its replays and suspended races): 1 the original's
// drivers, else ours for a bigger field (sim::ai::Field::set_crowd).
inline constexpr const char* kOriginalDrivers = "original_drivers";

// Start place `slot` (from 0), at or past the road's own places. The road's places are measured against the main line: how far
// along, where across the road. The made ones continue them behind the last: two lanes as far apart as the road's last two
// places, in turn, each half the rows' mean spacing behind the one before (6 .. 8 m, so that a long field keeps to the start
// straight). The lanes keep to the grid's own surface and off the pit lane, close up where the road is narrower, and a place
// with a wall in its way is brought toward the road's middle. Every car faces along the line. None for a place the road has,
// without the main line or two places to go on from, or with no room left on the lap.
std::optional<course::Runway::Place> made_grid_place(const course::Runway& road, const sim::ai::CourseLines& lines, int slot);

// A rolling start's last place behind the line and the gap between places (metres), the course's own for a field of six or
// fewer. A bigger one starts from far enough back that its first car is 100 m or more behind the line, past twelve cars 12 m
// apart at most.
struct RollingField {
    int back, spacing;
};
RollingField rolling_field(int back, int spacing, int cars);

} // namespace gt4r::race
