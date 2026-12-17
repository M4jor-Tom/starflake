#include "Tests/fixture.hpp"
#include "Tests/require.hpp"
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

namespace {
using nlohmann::json;
constexpr double tick = 1.0 / 60;
const float inf = std::numeric_limits<float>::infinity();

// Pirates detect at 800 and keep 250; their blaster reaches only 500, inside detection.
json galaxy() {
    auto g = fixture::core();
    g["weapon_blueprints"][1]["max_range"] = 500;
    return g;
}

model::RaiderShip raider(sim::V at = {}, const char *type = "pirate",
                         model::Attitude facing = {0, 0, 0, 1}) {
    model::RaiderShip r{};
    r.id = model::RaiderShipId{std::string("raider-") + type};
    r.raider_type = model::RaiderTypeId{type};
    r.structure = {model::Amount{40}, model::Amount{40}};
    r.position = sim::xyz(at);
    r.velocity = model::Vector3D{};
    r.orientation = facing;
    return r;
}

// The raider's decision with the pilot ship at the offset from it.
sim::Intent at(sim::Session &s, const model::RaiderShip &r, sim::V offset) {
    s.pilot().position = sim::xyz(sim::vec(r.position) + offset);
    return sim::decide(r, s.pilot(), s.catalog(), s.spec().tuning.raider_ai);
}

bool idle(const sim::Intent &i) { return i.turn == sim::V{} && i.throttle == 0 && !i.fire; }

const model::Attitude yaw90{0, std::sqrt(0.5f), 0, std::sqrt(0.5f)};
const model::Attitude about_face{0, 1, 0, 0};

void ranges() {
    auto s = fixture::empty(galaxy());
    const auto r = raider();
    require(idle(at(s, r, {0, 0, -800})), "exactly at detection range: idle");
    const auto seen = at(s, r, {0, 0, -std::nextafter(800.0f, 0.0f)});
    require(seen.throttle == 1 && !seen.fire && seen.turn == sim::V{}, "just inside detection");
    require(at(s, r, {0, 0, -250}).throttle == 0, "exactly at keep distance: no thrust");
    require(at(s, r, {0, 0, -std::nextafter(250.0f, inf)}).throttle == 1, "beyond keep: thrust");
    require(!at(s, r, {0, 0, -500}).fire, "exactly at longest range: no fire");
    require(at(s, r, {0, 0, -std::nextafter(500.0f, 0.0f)}).fire, "inside longest range: fire");
    const float cone = s.spec().tuning.raider_ai.aim_cone;
    for (const float margin : {-1e-3f, 1e-3f}) {
        const float a = cone + margin;
        const auto cmd = at(s, r, sim::V{std::sin(a), 0, -std::cos(a)} * 300);
        require(cmd.fire == (margin < 0), "aim cone is strict");
    }
}

void steering() {
    auto s = fixture::empty(galaxy());
    const auto r = raider();
    require(at(s, r, {0, 0, 100}).turn == sim::V(0, -1, 0), "behind tie turns right");
    require(at(s, r, {-10, 0, 100}).turn == sim::V(0, 1, 0), "behind left turns left");
    require(at(s, r, {10, 0, 100}).turn == sim::V(0, -1, 0), "behind right turns right");
    require(at(s, r, {0, 100, 0}).turn == sim::V(1, 0, 0), "above: full pitch up");
    require(at(s, r, {100, 0, -100}).turn == sim::V(0, -1, 0), "far off the nose: capped yaw");
    const auto offset = sim::V{0.05f, 0.02f, -1}.normalized();
    const auto gain = s.spec().tuning.raider_ai.steering_gain;
    const auto cmd = at(s, r, offset * 300);
    require(std::abs(cmd.turn.x - offset.y * gain) < 1e-5f &&
                std::abs(cmd.turn.y + offset.x * gain) < 1e-5f && cmd.turn.z == 0,
            "near the nose: offsets times gain, never roll");
    const auto same = at(s, r, {});
    require(same.turn == sim::V{} && same.throttle == 0, "coincident: no turn, no thrust, no NaN");

    const auto turned = raider({}, "pirate", yaw90);
    const auto ahead = at(s, turned, {-300, 0, 0});
    require(ahead.turn.length() < 1e-5f && ahead.fire, "rotated raider sees the pilot ahead");
    require(at(s, turned, {0, 0, -300}).turn.y == -1, "rotated raider: pilot on its right");
}

void unarmed() {
    auto g = galaxy();
    g["ship_blueprints"][1]["weapons"] = json::array();
    auto s = fixture::empty(g);
    require(!at(s, raider(), {0, 0, -100}).fire, "no weapon, no fire");
}

std::vector<sim::Shot> raider_shots(const sim::Session &s) {
    std::vector<sim::Shot> out;
    for (const auto &shot : s.shots)
        if (!shot.by_pilot)
            out.push_back(shot);
    return out;
}

void in_step() {
    auto s = fixture::empty(galaxy());
    s.system().raider_ships.push_back(raider({0, 0, -400}, "pirate", about_face));
    s.step(tick, {});
    const auto shots = raider_shots(s);
    require(shots.size() == 1, "raider fires through step");
    require((shots[0].origin - sim::V{0, 0, -386}).length() < 1e-3f, "fires from the old nose");
    require((shots[0].position - shots[0].origin).length() > 0, "raider shot resolved this tick");
    const auto &moved = s.system().raider_ships[0];
    require(sim::velocity(moved).z > 0 && moved.position.z > -400, "then flies toward the pilot");

    auto late = fixture::empty(galaxy());
    late.pilot().velocity = model::Vector3D{0, 0, -60};
    late.system().raider_ships.push_back(raider({0, 0, -800.5f}));
    late.step(tick, {});
    require(sim::velocity(late.system().raider_ships[0]).length() > 0,
            "raiders decide after the pilot moved");

    auto far = fixture::empty(galaxy());
    far.pilot().position = {0, 0, -4400};
    far.system().raider_ships.push_back(raider({0, 0, -5100}, "pirate", about_face));
    far.step(tick, {});
    require(sim::vec(far.system().raider_ships[0].position).length() > 5000,
            "raiders fly without system bounds");
}

void two_mounts() {
    auto s = fixture::empty(galaxy());
    s.system().raider_ships.push_back(raider({0, 0, -300}, "enforcer", about_face));
    s.step(tick, {});
    const auto shots = raider_shots(s);
    require(shots.size() == 2 && shots[0].weapon.value != shots[1].weapon.value,
            "each distinct mount fires");
}

// A raider that fired in Alpha Centauri keeps its pose and cooldown while the pilot is away.
void off_system_frozen() {
    auto s = fixture::start(galaxy(), fixture::docs());
    s.pilot().fuel = model::Amount{150};
    s.press("jump");
    require(s.pilot().current_system.value == "alpha_centauri", "at Alpha");
    auto &guard = s.system().raider_ships.at(0);
    guard.position = {0, 0, 400};
    guard.orientation = about_face;
    guard.velocity = model::Vector3D{};
    model::FuelPod pod{};
    pod.id = model::FuelPodId{"kept"};
    pod.position = {0, 0, 700};
    pod.fuel_amount = model::Amount{5};
    s.system().fuel_pods.push_back(pod);
    s.step(tick, {});
    require(raider_shots(s).size() == 1, "guard fires before the pilot leaves");
    const auto before = s.system();
    s.pilot().fuel = model::Amount{150};
    s.press("jump");
    for (int i = 0; i < 180; ++i)
        s.step(tick, {});
    s.pilot().fuel = model::Amount{150};
    s.press("jump");
    require(s.pilot().current_system.value == "alpha_centauri", "back at Alpha");
    const auto &after = s.system();
    for (std::size_t i = 0; i < before.raider_ships.size(); ++i) {
        const auto &a = before.raider_ships[i], &b = after.raider_ships.at(i);
        require(sim::vec(a.position) == sim::vec(b.position) &&
                    sim::velocity(a) == sim::velocity(b) && sim::rotation(a) == sim::rotation(b),
                "off-system raiders keep their pose");
    }
    require(sim::vec(after.fuel_pods.at(0).position) == sim::vec(before.fuel_pods.at(0).position),
            "off-system pod kept");
    s.step(tick, {});
    require(raider_shots(s).empty(), "off-system cooldown did not run down");
}
} // namespace

void encounter_checks() {
    ranges();
    steering();
    unarmed();
    in_step();
    two_mounts();
    off_system_frozen();
}
