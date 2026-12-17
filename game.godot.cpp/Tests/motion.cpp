#include "Tests/fixture.hpp"
#include "Tests/require.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using nlohmann::json;
} // namespace

void camera_checks() {
    auto s = fixture::start();
    const auto target = sim::vec(s.pilot().position) +
                        sim::rotation(s.pilot()).xform(sim::vec(s.camera_rig().offset));
    require((s.camera.position - target).length() < 0.001f, "camera starts snapped");
    const auto old = s.camera.position;
    const auto old_rotation = s.camera.rotation;
    const auto dt = 1.0 / 60;
    s.step(dt, {sim::V{1, 1, 0}, 1, false});
    const auto goal = sim::vec(s.pilot().position) +
                      sim::rotation(s.pilot()).xform(sim::vec(s.camera_rig().offset));
    const auto expected = (goal - old) * std::exp(-s.camera_rig().follow_rate * dt);
    require((goal - s.camera.position - expected).length() < 0.001f, "camera gap");
    require(s.camera.rotation != old_rotation, "camera aim changes immediately on turn");
    require(s.camera.rotation == sim::rotation(s.pilot()), "camera aim matches ship instantly");

    s.pilot().fuel = model::Amount{59};
    s.camera.position += sim::V{3, 0, 0};
    const auto refused = s.camera.position;
    s.press("jump");
    require((s.camera.position - refused).length() < 0.001f, "refused jump does not snap");
    s.pilot().fuel = model::Amount{60};
    s.press("jump");
    const auto jumped = sim::vec(s.pilot().position) +
                        sim::rotation(s.pilot()).xform(sim::vec(s.camera_rig().offset));
    require((s.camera.position - jumped).length() < 0.001f, "jump snaps camera");
    s.camera.position += sim::V{5, 0, 0};
    const auto displaced_camera = s.camera.position;
    s.arrive();
    require(s.camera.position == displaced_camera, "arrival does not snap camera");

    for (const float throttle : {1.0f, -1.0f}) {
        auto moving = fixture::start();
        constexpr double tick = 1.0 / 60;
        for (int i = 0; i < 600; ++i)
            moving.step(tick, {{}, throttle, false});
        const auto relative = moving.camera.position - sim::vec(moving.pilot().position);
        const auto speed = moving.catalog().ship(moving.pilot().ship_blueprint).max_speed.value;
        const auto excess =
            speed * static_cast<float>(tick) / std::expm1(moving.camera_rig().follow_rate * tick);
        const auto expected_depth = throttle > 0 ? moving.camera_rig().offset.z + excess
                                                 : moving.camera_rig().offset.z - excess;
        require(std::abs(relative.z - expected_depth) < 0.1f, "moving chase camera steady depth");
    }
}

void motion_checks() {
    auto galaxy = fixture::core();
    galaxy["star_systems"][0]["asteroid_fields"] = json::array();
    galaxy["star_systems"][0]["raider_packs"] = json::array();
    auto s = fixture::start(galaxy, fixture::docs());
    auto &p = s.pilot();
    const auto before = p.position.z;
    const auto &bp = s.catalog().ship(p.ship_blueprint);
    s.step(1.0 / 60, {{}, 1, false});
    require(std::abs(sim::velocity(p).z + bp.acceleration.value / 60) < 1e-4, "thrust");
    require(p.position.z < before, "nose is -Z");
    const auto up = sim::rotation(p).xform(sim::V{0, 1, 0});
    require(up.y > 0.999f, "local up");

    auto reverse = fixture::start(galaxy, fixture::docs());
    reverse.step(1.0, {{}, -1, false});
    require(std::abs(sim::velocity(reverse.pilot()).z - bp.acceleration.value) < 1e-4,
            "reverse thrust");
    auto &coasting = reverse.pilot();
    coasting.velocity = model::Vector3D{0, 0, 0.01f};
    reverse.step(1.0, {});
    require(sim::velocity(coasting).length_squared() == 0, "drag reaches exact rest");

    auto cap = fixture::start(galaxy, fixture::docs());
    cap.pilot().velocity = model::Vector3D{0, 0, -bp.max_speed.value};
    cap.step(1.0, {{}, 1, false});
    require(std::abs(sim::velocity(cap.pilot()).length() - bp.max_speed.value) < 1e-3, "speed cap");
    const std::vector<std::string_view> opposing{"thrust",     "reverse",   "pitch_up",
                                                 "pitch_down", "yaw_left",  "yaw_right",
                                                 "roll_left",  "roll_right"};
    const auto intent = sim::held_intent(opposing);
    require(intent.throttle == 0 && intent.turn == sim::V{}, "opposing actions cancel");
    require(sim::signed_axis({"thrust"}, "thrust", "reverse") == 1 &&
                sim::signed_axis({"reverse"}, "thrust", "reverse") == -1,
            "signed held axes");
    const std::vector<std::pair<std::string_view, sim::V>> signs{
        {"pitch_up", {1, 0, 0}},   {"pitch_down", {-1, 0, 0}}, {"yaw_left", {0, 1, 0}},
        {"yaw_right", {0, -1, 0}}, {"roll_left", {0, 0, 1}},   {"roll_right", {0, 0, -1}}};
    for (const auto &[action, expected_turn] : signs) {
        require(sim::held_intent({action}).turn == expected_turn, "six turn signs");
        auto single_turn = fixture::start(galaxy, fixture::docs());
        auto &single_ship = single_turn.pilot();
        const sim::Q base{sim::V{0, 1, 0}, 0.7f};
        single_ship.orientation = model::Attitude{base.x, base.y, base.z, base.w};
        single_turn.step(1.0 / 60, sim::held_intent({action}));
        const auto rotated = sim::rotation(single_ship);
        const auto wanted = (base * sim::Q{expected_turn, bp.turn_rate.value / 60}).normalized();
        require(std::abs(std::abs(rotated.dot(wanted)) - 1) < 1e-5, "local rotation sign and axis");
    }

    auto opposing_ship = fixture::start(galaxy, fixture::docs());
    opposing_ship.pilot().velocity = model::Vector3D{0, 0, -30};
    opposing_ship.step(1.0 / 60, sim::held_intent(opposing));
    require(sim::velocity(opposing_ship.pilot()).length() < 30, "opposing throttle drags");

    auto turning = fixture::start(galaxy, fixture::docs());
    auto &turn_ship = turning.pilot();
    const sim::Q initial{sim::V{0, 1, 0}, 0.7f};
    turn_ship.orientation = model::Attitude{initial.x, initial.y, initial.z, initial.w};
    const auto expected =
        (initial * sim::Q{sim::V{1, 1, 0}.normalized(), bp.turn_rate.value / 60}).normalized();
    turning.step(1.0 / 60, {sim::V{1, 1, 0}, 0, false});
    const auto actual = sim::rotation(turn_ship);
    require(std::abs(std::abs(actual.dot(expected)) - 1) < 1e-5, "combined local turn");
    const auto angle = 2 * std::acos(std::min(1.0f, std::abs(initial.dot(actual))));
    require(angle <= bp.turn_rate.value / 60 + 1e-4, "combined turn rate capped");
    auto weak_turn = fixture::start(galaxy, fixture::docs());
    const auto weak_start = sim::rotation(weak_turn.pilot());
    weak_turn.step(1.0 / 60, {sim::V{0.2f, 0.2f, 0}, 0, false});
    const auto weak_delta =
        2 * std::acos(std::min(1.0f, std::abs(weak_start.dot(sim::rotation(weak_turn.pilot())))));
    require(std::abs(weak_delta - bp.turn_rate.value / 60 * std::sqrt(0.08f)) < 1e-4,
            "weak combined turn is not increased");
    auto sliding = fixture::start(galaxy, fixture::docs());
    sliding.pilot().velocity = model::Vector3D{0, 0, -30};
    sliding.step(1.0 / 60, {sim::V{1, 1, 0}, 0, false});
    require(sim::velocity(sliding.pilot()).normalized().dot(sim::V{0, 0, -1}) > 0.999f,
            "turning preserves velocity direction");
}

void bounds_and_pause_checks() {
    auto s = fixture::start();
    auto &ship = s.pilot();
    ship.position = model::Vector3D{10001, 0, 0};
    ship.velocity = model::Vector3D{3, 4, 0};
    s.step(1.0 / 60, {});
    const auto bounds = s.catalog().system(ship.current_system).bounds_radius.value;
    require(std::abs(sim::vec(ship.position).length() - bounds) < 0.001f, "pilot bound projection");
    require(std::abs(sim::velocity(ship).x) < 0.001f && sim::velocity(ship).y > 3.1f,
            "pilot retains tangent velocity");

    const auto position = ship.position;
    const auto camera = s.camera.position;
    s.paused = true;
    s.step(1.0, {{}, 1, false});
    require(ship.position.x == position.x && ship.position.y == position.y &&
                ship.position.z == position.z && s.camera.position == camera,
            "paused tick freezes ship and camera");
    s.paused = false;
    s.quit = true;
    s.step(1.0, {{}, 1, false});
    require(ship.position.x == position.x && ship.position.y == position.y &&
                ship.position.z == position.z,
            "closed tick freezes ship");

    for (const double invalid : {-0.1, std::numeric_limits<double>::infinity(),
                                 std::numeric_limits<double>::quiet_NaN()}) {
        try {
            s.step(invalid, {});
            require(false, "invalid dt rejected");
        } catch (const std::invalid_argument &) {
        }
    }
}
