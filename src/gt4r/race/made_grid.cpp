#include "gt4r/race/made_grid.h"

#include "gt4r/sim/ground.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace gt4r::race {

using course::Vec3;
using gt3r::ee::F;
using sim::ai::CourseLines;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kSpanStep = 0.5f, kSpanMax = 25.0f;     // the road's reach across: sampled every, out to (metres)
constexpr float kHalfLength = 2.4f, kHalfWidth = 1.0f;  // a car's outline about its place
constexpr float kWallRoom = 0.3f;                       // kept between the outline and a wall
constexpr float kLevel = 1.5f;                          // a step in height that is another level of the road

// The main line at a race distance: its point, and the ways along and across it in the plane.
struct LinePlace {
    Vec3 at;
    float heading = 0; // as Runway::Place has it: along is (sin, cos)
    float fx = 0, fz = 0, sx = 0, sz = 0;
};

bool line_place(const CourseLines& lines, int line, float s, LinePlace& o) {
    CourseLines::StartPlace p;
    if (!lines.start_place(line, F(s), false, p)) return false;
    o.at = {p.x.host(), p.h.host(), -p.y.host()};
    o.heading = p.heading.host() - kPi; // (the record's heading is the place's turned half a turn)
    o.fx = std::sin(o.heading), o.fz = std::cos(o.heading);
    o.sx = o.fz, o.sz = -o.fx;
    return true;
}

// The road's surface under a point near height y: false off it or on another level.
bool surface(const sim::RoadGround& ground, float x, float y, float z, sim::GroundHit& hit) {
    return ground.cast_down({x, y + kLevel, z}, hit) && std::fabs(hit.point.y - y) <= kLevel;
}

// The walls near a point.
struct Walls {
    struct Segment {
        float ax, az, bx, bz;
    };
    std::vector<Segment> list;

    Walls(const course::Runway& road, const Vec3& p, float reach) {
        for (const auto& [i, j] : road.wall_segments()) {
            const Vec3 &a = road.wall_vertices[i].pos, &b = road.wall_vertices[j].pos;
            if (std::min(a.x, b.x) > p.x + reach || std::max(a.x, b.x) < p.x - reach) continue;
            if (std::min(a.z, b.z) > p.z + reach || std::max(a.z, b.z) < p.z - reach) continue;
            if (std::min(a.y, b.y) > p.y + 6.0f || std::max(a.y, b.y) < p.y - 6.0f) continue; // (a wall of another level)
            list.push_back({a.x, a.z, b.x, b.z});
        }
    }
    // Whether a wall crosses (or touches) the straight from a to b.
    bool between(float ax, float az, float bx, float bz) const {
        const auto side = [](float ox, float oz, float px, float pz, float qx, float qz) { return (px - ox) * (qz - oz) - (pz - oz) * (qx - ox); };
        const auto apart = [](float u, float v) { return (u > 0 && v > 0) || (u < 0 && v < 0); };
        for (const Segment& w : list)
            if (!apart(side(ax, az, bx, bz, w.ax, w.az), side(ax, az, bx, bz, w.bx, w.bz)) && !apart(side(w.ax, w.az, w.bx, w.bz, ax, az), side(w.ax, w.az, w.bx, w.bz, bx, bz))) return true;
        return false;
    }
};

// The road across the line at a race distance: how far the grid's surface reaches either way of the line (metres along the
// way across: lo < hi; both 0 off the road).
struct Across {
    LinePlace line;
    float lo = 0, hi = 0;
    u8 material = 0;
    bool road = false;
};

bool road_across(const course::Runway& road, const CourseLines& lines, float s, int material, Across& o) {
    if (!line_place(lines, CourseLines::kMain, s, o.line)) return false;
    const sim::RoadGround& ground = *lines.ground();
    const LinePlace& l = o.line;
    // The grid's surface at `a` metres across, the pit lane's not taken.
    const auto on = [&](float a, float& y) {
        sim::GroundHit h;
        if (!surface(ground, l.at.x + l.sx * a, y, l.at.z + l.sz * a, h) || h.material != o.material || (h.flags & 1)) return false;
        y = h.point.y;
        return true;
    };
    sim::GroundHit under;
    if (!surface(ground, l.at.x, l.at.y, l.at.z, under)) return true;
    o.material = material >= 0 ? u8(material) : under.material;
    float from = 0, from_y = under.point.y;
    if (float y = from_y; !on(0, y)) { // (the line over a kerb or the grass: the nearest of the grid's surface within 6 m)
        bool found = false;
        for (float d = kSpanStep; d <= 6.0f && !found; d += kSpanStep)
            for (const float a : {-d, d})
                if (y = under.point.y; !found && on(a, y)) from = a, from_y = y, found = true;
        if (!found) { // (none there: the line's own surface)
            o.material = under.material;
            if (y = from_y; !on(0, y)) return true;
        }
    }
    o.road = true;
    const Walls walls(road, l.at, kSpanMax + 1);
    for (const float way : {-1.0f, 1.0f}) {
        float reach = from, y = from_y;
        for (float d = kSpanStep; d <= kSpanMax; d += kSpanStep) {
            const float a = from + way * d;
            if (!on(a, y) || walls.between(l.at.x, l.at.z, l.at.x + l.sx * a, l.at.z + l.sz * a)) break;
            reach = a;
        }
        (way < 0 ? o.lo : o.hi) = reach;
    }
    // Where the pit lane's line has left the main one, no further than half way to it (the road widened for the lane's mouth).
    if (LinePlace pit; lines.resolve(CourseLines::kPitLane) == CourseLines::kPitLane && line_place(lines, CourseLines::kPitLane, s, pit)) {
        const float half = ((pit.at.x - l.at.x) * l.sx + (pit.at.z - l.at.z) * l.sz) * 0.5f;
        if (half > 2 && half < o.hi) o.hi = std::max(half, o.lo);
        if (half < -2 && half > o.lo) o.lo = std::min(half, o.hi);
    }
    return true;
}

} // namespace

std::optional<course::Runway::Place> made_grid_place(const course::Runway& road, const CourseLines& lines, int slot) {
    const int n = int(road.grid.size());
    const sim::RoadGround* ground = lines.ground();
    const float lap = road.length;
    if (!ground || n < 2 || slot < n || lap <= 0 || lines.resolve(CourseLines::kMain) < 0) return {};
    // The road's own places against the line: at the place's distance by the checkpoints, moved on by what is left along the line.
    struct Measured {
        float dist, lat, share; // race distance; across from the line; across the road, 0 its left reach .. 1 its right
    };
    std::vector<Measured> places;
    int material = -1;
    for (const course::Runway::Place& g : road.grid) {
        sim::GroundHit h;
        if (material < 0 && ground->at_place(g.pos, h)) material = h.material;
        float d = 0, lat = 0;
        if (!lines.distance(g.pos.x, -g.pos.z, g.pos.y, d)) return {};
        for (int pass = 0; pass < 3; ++pass) {
            LinePlace l;
            if (!line_place(lines, CourseLines::kMain, d, l)) return {};
            const float dx = g.pos.x - l.at.x, dz = g.pos.z - l.at.z;
            lat = dx * l.sx + dz * l.sz;
            if (pass < 2) d += dx * l.fx + dz * l.fz;
        }
        Across o;
        if (!road_across(road, lines, d, material, o)) return {};
        const float share = o.hi - o.lo > 1 ? std::clamp((lat - o.lo) / (o.hi - o.lo), 0.0f, 1.0f) : 0.5f;
        if (d < 0) d += lap;
        if (d > lap * 0.5f) d -= lap; // (behind the line)
        places.push_back({d, lat, share});
    }
    std::stable_sort(places.begin(), places.end(), [](const Measured& a, const Measured& b) { return a.dist > b.dist; });
    // The rows' mean spacing: a place to the one two behind it.
    float gap = 16;
    if (n > 2) {
        float sum = 0;
        for (size_t i = 0; i + 2 < places.size(); ++i) sum += places[i].dist - places[i + 2].dist;
        gap = sum / float(n - 2);
    } else {
        gap = (places[0].dist - places[1].dist) * 2;
    }
    if (gap < 4 || gap > 60) gap = 16;
    const float step = std::clamp(gap * 0.5f, 6.0f, 8.0f);
    // The lane: the place before the last one's first, then in turn, about the middle of the two's share of the road.
    const int e = slot - n;
    const Measured &last = places.back(), &other = places[places.size() - 2];
    const float centre = (last.share + other.share) * 0.5f;
    float offset = (e % 2 ? last.lat - other.lat : other.lat - last.lat) * 0.5f;
    const float dist = last.dist - float(e + 1) * step;
    if (dist < 30 - lap) return {};
    Across o;
    if (!road_across(road, lines, dist, material, o)) return {};
    const LinePlace& l = o.line;
    // The lanes within the road, a car's half width and a little in from either reach: closed up where there is no room.
    const float mid = (o.lo + o.hi) * 0.5f, room = std::max(0.0f, (o.hi - o.lo) * 0.5f - 1.2f);
    offset = std::clamp(offset, -room, room);
    const float reach = room - std::fabs(offset);
    const float want = std::clamp(o.lo + centre * (o.hi - o.lo), mid - reach, mid + reach) + offset;
    const Walls walls(road, l.at, 50);
    // The line beside the place and 10, 20 and 30 m on.
    std::array<LinePlace, 4> on;
    on.fill(l);
    for (size_t k = 1; k < on.size(); ++k)
        if (!line_place(lines, CourseLines::kMain, dist + 10 * float(k), on[k])) on[k] = l;
    const auto x_at = [&](float along, float across) { return l.at.x + l.fx * along + l.sx * across; };
    const auto z_at = [&](float along, float across) { return l.at.z + l.fz * along + l.sz * across; };
    // No wall through the outline, nor between the line and the place's far side, beside it and on ahead (an island's blind end).
    const auto clear_of_walls = [&](float lat) {
        const float a = kHalfLength + kWallRoom, w = kHalfWidth + kWallRoom;
        const std::array<std::array<float, 2>, 4> corner = {{{a, lat - w}, {a, lat + w}, {-a, lat + w}, {-a, lat - w}}};
        for (size_t c = 0; c < corner.size(); ++c) {
            const auto &p = corner[c], &q = corner[(c + 1) % corner.size()];
            if (walls.between(x_at(p[0], p[1]), z_at(p[0], p[1]), x_at(q[0], q[1]), z_at(q[0], q[1]))) return false;
        }
        const float side = lat < 0 ? lat - w : lat + w;
        return std::none_of(on.begin(), on.end(), [&](const LinePlace& p) { return walls.between(p.at.x, p.at.z, p.at.x + p.sx * side, p.at.z + p.sz * side); });
    };
    // Its nose, middle and tail, either side of each, on the grid's surface.
    const auto on_road = [&](float lat) {
        for (const float along : {-kHalfLength, 0.0f, kHalfLength})
            for (const float across : {-kHalfWidth, 0.0f, kHalfWidth}) {
                sim::GroundHit h;
                if (!surface(*ground, x_at(along, lat + across), l.at.y, z_at(along, lat + across), h) || h.material != o.material) return false;
            }
        return true;
    };
    // Toward the road's middle a quarter at a time until it stands clear; nowhere whole on the road: clear of the walls at
    // least, else on the line.
    float lat = 0;
    if (o.road) {
        constexpr std::array<float, 5> kShares{1, 0.75f, 0.5f, 0.25f, 0};
        const auto fit = [&](const auto& stands) {
            for (const float s : kShares)
                if (lat = mid + (want - mid) * s; stands(lat)) return true;
            return false;
        };
        if (!fit([&](float a) { return clear_of_walls(a) && on_road(a); }) && !fit(clear_of_walls)) lat = 0;
    }
    course::Runway::Place place;
    place.pos = {x_at(0, lat), l.at.y, z_at(0, lat)}, place.heading = l.heading;
    if (sim::GroundHit h; ground->at_place(place.pos, h)) place.pos.y = h.point.y;
    return place;
}

RollingField rolling_field(int back, int spacing, int cars) {
    if (cars <= kOriginalField) return {back, spacing};
    if (cars > 2 * kOriginalField) spacing = std::min(spacing, 12);
    return {std::max(back, 100 + spacing * (cars - 1)), spacing};
}

} // namespace gt4r::race
