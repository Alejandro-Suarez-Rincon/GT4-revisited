// A field bigger than the original's six cars (ours: Quick race's custom race): the start places made past a course's own
// (race/made_grid.h), the race's cap on its opponents, the slipstream and the pit boxes of the cars past the sixth.

#include "test_framework.h"

#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/formats/db/race_events.h"
#include "gt4r/race/made_grid.h"
#include "gt4r/race/race_start.h"
#include "gt4r/sim/ai/grid.h"
#include "gt4r/sim/ai/pit_stops.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/session.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <utility>

using namespace gt4r;

namespace {

constexpr int kField = 32;
const std::vector<std::string> kCars{"nsx_r_02", "ford_gt_05", "viper_gts_99", "zonda_c12_00", "ctr_87", "slr_mclaren_03", "rs200_84", "clio_sport_v6_00", "esprit_turbo_hc_87", "s500_63", "ka_01", "nsx_r_02"};

// Any release's disc of Gran Turismo 4 (the online public test's set-up has places of its own).
Disc* gt4_disc() {
    for (const auto& d : test::discs())
        if (d->info().game == Game::GT4 && !test::online_test(*d) && sim::Program::load(*d).known()) return d.get();
    return nullptr;
}

std::optional<Bytes> read_file(Disc& disc, const std::string& path) {
    const gt3r::Volume::Entry* e = disc.volume().find(path);
    return e ? std::optional<Bytes>(disc.volume().read(*e)) : std::nullopt;
}

std::shared_ptr<const course::Runway> load_road(Disc& disc, const std::string& course) {
    const std::optional<Bytes> data = read_file(disc, "crs/" + course);
    if (!data || !course::CourseFile::looks_like_course(*data)) return nullptr;
    std::optional<course::Runway> road = course::course_road(course::CourseFile::parse(*data), *data);
    return road ? std::make_shared<const course::Runway>(std::move(*road)) : nullptr;
}

float apart(const course::Vec3& a, const course::Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

// A race of kField computer drivers from the grid, the cars past the road's places on the made ones.
struct Race {
    std::shared_ptr<const course::Runway> road;
    std::unique_ptr<sim::Session> session;
    std::unique_ptr<sim::ai::Field> field;
    std::vector<race::CarInput> in{size_t(kField)};
    std::vector<sim::Entry> entries;
};

Race race_on(Disc& disc, const std::string& course) {
    Race r;
    db::SpecDb db = sim::ai::open_specdb(disc);
    const sim::Program program = sim::Program::load(disc);
    r.road = load_road(disc, course);
    const std::optional<course::AiData> data = sim::ai::Field::read(disc, course);
    CHECK(data.has_value());
    const sim::RoadGround ground(*r.road);
    const sim::ai::CourseLines lines(*data, ground, sim::ai::Tables::load(program));
    std::vector<sim::Entry> entries{size_t(kField)};
    std::vector<size_t> computer;
    for (size_t i = 0; i < entries.size(); ++i) {
        CHECK(sim::stock_car(db, program, kCars[i % kCars.size()], entries[i].equipment));
        entries[i].control = 2;
        if (i >= r.road->grid.size()) entries[i].place = race::made_grid_place(*r.road, lines, int(i));
        computer.push_back(i);
    }
    r.session = std::make_unique<sim::Session>(db, program, r.road, entries, sim::course_row(db, course));
    r.field = sim::ai::Field::open(disc, course, *r.session, computer);
    r.field->set_crowd(true);
    for (int k = 0; k < sim::Session::kHoldSteps; ++k) r.field->hold(r.in), r.session->hold_once(r.in);
    r.entries = std::move(entries);
    return r;
}

// A street between houses: the drivers pass and give room where the walls leave it, and back out of a corner slowly. Counted: the
// cars that lose more than 30 km/h in 0.15 s, and the fastest any backs out.
void race_between_walls(const std::string& course, int cars, int most_blows) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const Race grid = race_on(*disc, course);
    std::vector<sim::ai::FieldCar> field{size_t(cars)};
    for (size_t i = 0; i < field.size(); ++i) field[i].name = kCars[i % kCars.size()], field[i].entry = grid.entries[i];
    std::vector<std::array<float, 9>> before(field.size(), std::array<float, 9>{});
    std::vector<int> last(field.size(), -120);
    int step = 0, blows = 0;
    float back = 0;
    const auto count = [&](const sim::Session& s, const sim::ai::Field& f) {
        for (size_t i = 0; i < before.size(); ++i) {
            const float v = s.record(i).speed.host() * 3.6f, was = std::exchange(before[i][size_t(step % 9)], v);
            if (was - v > 30 && step - last[i] >= 120) ++blows, last[i] = step;
            if (f.snapshot(i).state == 1) back = std::max(back, -v);
        }
        ++step;
    };
    sim::ai::run_field(*disc, course, field, 3, {}, 150, count, [&](sim::Session&, sim::ai::Field& f) {
        if (step == 0) f.set_crowd(true);
    });
    std::printf("  %s: %d blows, backing out at %.0f km/h at most\n", course.c_str(), blows, double(back));
    CHECK(blows <= most_blows);
    CHECK(back < 25);
}

// Every car away from the grid and racing after a minute, none left standing, no two through each other at the start.
void race_away(const std::string& course) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    Race r = race_on(*disc, course);
    std::vector<double> gone(size_t(kField), 0);
    int drafts = 0;
    float closest = std::numeric_limits<float>::max();
    for (int i = 0; i < kField; ++i)
        for (int j = 0; j < i; ++j) closest = std::min(closest, apart(r.session->cars()[size_t(i)].position, r.session->cars()[size_t(j)].position));
    for (int step = 0; step < 60 * 60; ++step) {
        r.field->drive(r.in);
        r.session->step_once(r.in);
        for (size_t i = 0; i < gone.size(); ++i) {
            gone[i] += double(r.session->cars()[i].speed) / 60;
            if (i >= 6 && r.session->record(i).slip_target > gt3r::ee::F::raw(0)) ++drafts;
        }
    }
    const auto [least, most] = std::minmax_element(gone.begin(), gone.end());
    std::printf("  %s: closest at the start %.1f m, gone %.0f .. %.0f m in a minute, %d steps of the last six in a slipstream\n", course.c_str(), double(closest), *least, *most, drafts);
    CHECK(closest > 4.6f);
    CHECK(*least > 600);
    CHECK(drafts > 0);
}

} // namespace

// Every course of races of two cars or more, 32 cars: a made place for each past the road's own, behind them in order, on
// the road and clear of every other car.
TEST(made_grid_places) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const db::RaceEvents events(db, [disc](const std::string& path) { return read_file(*disc, path); });
    const sim::ai::Tables tables = sim::ai::Tables::load(sim::Program::load(*disc));
    int courses = 0, made = 0;
    for (const std::string& name : disc->volume().list_dir("crs/")) {
        if (name.find('.') != std::string::npos || name.find('/') != std::string::npos || events.course_cars(name) < 2 || name == "lasvegas") continue; // (a drag strip: two)
        const std::shared_ptr<const course::Runway> road = load_road(*disc, name);
        const std::optional<course::AiData> data = sim::ai::Field::read(*disc, name);
        if (!road || !data || road->grid.size() < 2) continue; // (the test course's straights: one place)
        ++courses;
        const sim::RoadGround ground(*road);
        const sim::ai::CourseLines lines(*data, ground, tables);
        CHECK(!race::made_grid_place(*road, lines, int(road->grid.size()) - 1)); // (the road's own)
        std::vector<course::Runway::Place> all = road->grid;
        sim::GroundHit first;
        CHECK(ground.at_place(all[0].pos, first));
        float before = std::numeric_limits<float>::max();
        std::array<bool, 256> line{}; // (what the main line runs on: a loose course's road is of several)
        for (float s = 0; s < road->length; s += 10) {
            sim::ai::CourseLines::StartPlace at;
            sim::GroundHit g;
            if (lines.start_place(sim::ai::CourseLines::kMain, gt3r::ee::F(s), false, at) && ground.under({at.x.host(), at.h.host() + 1, -at.y.host()}, g)) line[g.material] = true;
        }
        for (int k = int(road->grid.size()); k < kField; ++k) {
            const std::optional<course::Runway::Place> p = race::made_grid_place(*road, lines, k);
            if (!p) {
                std::printf("  FAIL %s: no place %d\n", name.c_str(), k);
                ++test::failures();
                break;
            }
            ++made;
            sim::GroundHit h;
            float v = 0;
            const auto paved = [](u8 m) { return m == 0 || m == 1 || m == 7; }; // (tarmac, a kerb, cobbles: a long field's road changes between them)
            const bool on = ground.at_place(p->pos, h) && (h.material == first.material || (paved(h.material) && paved(first.material)) || (!paved(h.material) && line[h.material])) && std::fabs(h.point.y - p->pos.y) < 0.01f;
            const bool along = lines.distance(p->pos.x, -p->pos.z, p->pos.y, v);
            if (v > road->length * 0.5f) v -= road->length;
            float closest = std::numeric_limits<float>::max();
            for (const course::Runway::Place& o : all) closest = std::min(closest, apart(o.pos, p->pos));
            const bool folded = name == "capri" && k > 28; // (a hairpin, whose other side the nearest point of the line is on)
            if (!on || !along || (v >= before + 1 && !folded) || closest < 4.6f) { // (two abreast in a bend)
                std::printf("  FAIL %s place %d: on the road %d, at %.1f m (the one before %.1f), %.1f m from another\n", name.c_str(), k, int(on), double(v), double(before), double(closest));
                ++test::failures();
            }
            before = v;
            all.push_back(*p);
        }
    }
    std::printf("  %d courses, %d places made\n", courses, made);
    CHECK(courses > 50 && made >= courses * (kField - 8));
}

// A long field's last cars, behind the line but in a sector before the last: no crossing counted yet. A rolling start's place
// and gaps: the course's own for six cars, room for a bigger field behind the line.
TEST(made_grid_start) {
    course::Runway road;
    road.length = 1000;
    race::StartRace r;
    r.road = &road, r.sectors = {300, 900};
    race::PlannedStart p;
    CHECK(race::planned_crossings(r, p, 850) == 1);
    p.made = true;
    CHECK(race::planned_crossings(r, p, 850) == 0 && race::planned_crossings(r, p, 20) == 1);
    const auto field = [](int back, int spacing, int cars) {
        const race::RollingField f = race::rolling_field(back, spacing, cars);
        return std::pair{f.back, f.spacing};
    };
    CHECK(field(400, 20, 6) == std::pair(400, 20) && field(180, 20, 6) == std::pair(180, 20) && field(400, 20, 12) == std::pair(400, 20));
    CHECK(field(180, 20, 12) == std::pair(320, 20) && field(400, 20, 32) == std::pair(472, 12) && field(400, 10, 32) == std::pair(410, 10));
}

TEST(made_grid_race_suzuka) { race_away("suzuka"); }
TEST(made_grid_race_apricot) { race_away("apricot"); }
TEST(made_grid_race_akasaka) { race_away("akasaka"); }
TEST(made_grid_race_trialmt) { race_away("trialmt"); }
TEST(made_grid_race_testcourse) { race_away("testcourse"); }
TEST(made_grid_race_r_yosemite) { race_away("r_yosemite"); }
TEST(made_grid_race_between_walls) { race_between_walls("assisi", 16, 10); }

// Arcade's row has six places: a request with more opponents (the custom race alone makes one) races them all, any other the row's.
TEST(made_grid_request) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const db::RaceEvents events(db, [disc](const std::string& path) { return read_file(*disc, path); });
    const std::optional<db::RaceEvent> row = events.event("sample_entry_6");
    CHECK(row && row->grid == race::kOriginalField);
    if (!row) return;
    menu::RaceRequest q;
    q.sequence = "single_race", q.race = "sample_entry_6";
    q.entries.assign(size_t(kField), "ka_01");
    q.max_entry = kField, q.overwrite_enemy_num = kField - 1;
    CHECK(sim::ai::grid_places(events, *row, q) == kField);
    CHECK(sim::ai::scripted_entries(q, kField).size() == size_t(kField - 1));
    q.max_entry = 6, q.overwrite_enemy_num = 5;
    CHECK(sim::ai::grid_places(events, *row, q) == 6);
    q.max_entry = kField;
    CHECK(sim::ai::grid_places(events, *row, q) == 6); // (five opponents: the row's)
    q.max_entry = 3, q.overwrite_enemy_num = 2;
    CHECK(sim::ai::grid_places(events, *row, q) == 3);
}

// 32 cars asked into the pits at Tsukuba, six boxes: the first car's its own, the others shared, every car served.
TEST(made_grid_pits) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    Race r = race_on(*disc, "tsukuba");
    sim::ai::PitStops pits(*r.field, sim::Program::load(*disc), size_t(kField), sim::ai::session_pit_hooks(*r.session));
    for (int i = 0; i < kField; ++i) {
        CHECK(pits.car(size_t(i)).box >= 3 && pits.car(size_t(i)).box <= 8);
        CHECK(i >= 6 || pits.car(size_t(i)).box == 8 - i);
        CHECK(i == 0 || pits.car(size_t(i)).box != 8);
    }
    int served = 0, step = 0;
    for (; step < 60 * 400 && served < kField; ++step) {
        if (step == 20 * 60)
            for (int i = 0; i < kField; ++i) pits.request(size_t(i));
        r.field->drive(r.in);
        pits.before(*r.field, r.in);
        r.session->step_once(r.in);
        pits.after(*r.session, *r.field);
        served = 0;
        for (int i = 0; i < kField; ++i) served += pits.stops(size_t(i)) > 0;
    }
    std::printf("  %d of %d cars served in %d s\n", served, kField, step / 60);
    CHECK(served == kField);
}
