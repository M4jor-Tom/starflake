#include "Game/bindings.hpp"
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
using fixture::tick;
using nlohmann::json;

void sight_geometry_checks() {
    auto probe = fixture::empty();
    const godot::Vector2 screen{1280, 720}, inset{10, 12};
    const auto limit = game::sight_limit(screen, inset);
    probe.point(game::relative_sight(probe.crosshair(), {160, 0}, 1.f / 720, limit));
    const auto ray = probe.aim_direction();
    probe.fit(game::sight_limit({1920, 1080}, inset));
    require(std::abs(probe.crosshair().x * 1080 - 240.f) < 0.001f, "resized offset");
    require(fixture::near(probe.aim_direction(), ray), "resize changed aim");
    auto s = fixture::empty();
    require(s.aim_direction() == sim::V{0, 0, -1}, "centred aim");
    s.step(fixture::tick, {});
    require(sim::nose(s.pilot()) == sim::V{0, 0, -1}, "centre turns");
    s.point({8.f / 720, 0});
    require(s.aim_direction().x > 0, "the neutral radius must not erase aim");
    s.step(fixture::tick, {});
    require(sim::nose(s.pilot()) == sim::V{0, 0, -1}, "neutral boundary turns");
    s.point({84.f / 720, 0});
    for (int i = 0; i < 6; ++i)
        s.step(fixture::tick, {});
    require(fixture::near(sim::nose(s.pilot()), {0.089879f, 0, -0.995953f}), "half turn persists");
    s.point(game::relative_sight(s.crosshair(), {1000, -1000}, 1.f / 720, limit));
    require(s.crosshair().is_equal_approx({630.f / 720, -348.f / 720}), "visible corner");
    s.point(game::relative_sight(s.crosshair(), {-1, 1}, 1.f / 720, limit));
    require(s.crosshair().is_equal_approx({629.f / 720, -347.f / 720}), "no stored overshoot");
    s.fit(game::sight_limit({800, 600}, inset));
    require(s.crosshair().is_equal_approx({390.f / 600, -288.f / 600}), "resize re-clamps");
    const auto aim = s.aim_direction();
    require(
        fixture::near(s.camera.rotation.inverse().xform(aim), {0.602782f, 0.445132f, -0.662202f}),
        "resized camera ray in the displayed frame");
    s.fit({std::numeric_limits<float>::infinity(), 0});
    s.fit({-1, 1});
    s.point({std::numeric_limits<float>::infinity(), 0});
    s.point({std::numeric_limits<float>::quiet_NaN(), 0});
    require(s.crosshair().is_equal_approx({390.f / 600, -288.f / 600}) && s.aim_direction() == aim,
            "invalid motion changes the sight or projection");

    auto smaller = fixture::empty();
    smaller.point({0.2f, -0.3f});
    smaller.fit(game::sight_limit({800, 600}, inset));
    require(smaller.crosshair() == godot::Vector2(0.2f, -0.3f), "fitting offset survives resize");
    smaller.fit({});
    require(smaller.crosshair() == godot::Vector2{}, "unusable sight room centres the sight");
}

void cursor_checks() {
    sight_geometry_checks();
    auto files = fixture::docs();
    auto controls = json::parse(files.at("controls"));
    controls["steering"]["neutral_vh"] = 20.0 / 720;
    controls["steering"]["full_vh"] = 100.0 / 720;
    files["controls"] = controls.dump();
    auto tuned = fixture::start(fixture::core(), files);
    tuned.point({0, -60.f / 720});
    tuned.step(0.1, {});
    require(fixture::near(sim::nose(tuned.pilot()), {0, 0.089879f, -0.995953f}),
            "authored response");

    controls["steering"]["neutral_vh"] = 0;
    files["controls"] = controls.dump();
    auto centred = fixture::start(fixture::core(), files);
    centred.step(fixture::tick, sim::held_intent({"roll_left"}));
    require(sim::rotation(centred.pilot()).z > 0, "zero neutral radius suppresses centred roll");

    auto inside_neutral = fixture::empty();
    inside_neutral.point({7.f / 720, 0});
    const auto centred_rotation = sim::rotation(inside_neutral.pilot());
    inside_neutral.step(tick, {});
    require(sim::rotation(inside_neutral.pilot()).is_equal_approx(centred_rotation),
            "sight inside neutral turns");
    auto full = fixture::empty();
    full.point({2.f / 9, 0});
    full.step(tick, {});
    auto beyond_full = fixture::empty();
    beyond_full.point({4.f / 9, 0});
    beyond_full.step(tick, {});
    require(sim::rotation(full.pilot()).is_equal_approx(sim::rotation(beyond_full.pilot())),
            "steering beyond full is not saturated");

    auto radial = fixture::empty();
    radial.point({7.f / 720, -7.f / 720});
    radial.step(0.1, {});
    require(fixture::near(sim::nose(radial.pilot()), {0.001591f, 0.001591f, -0.999997f}, 1e-5f),
            "two sub-neutral axes together exceed the neutral radius");

    auto diagonal = fixture::empty();
    diagonal.point({120.f / 720, -160.f / 720});
    diagonal.step(0.1, sim::held_intent({"roll_left"}));
    require(fixture::near(sim::nose(diagonal.pilot()), {0.069493f, 0.106121f, -0.991922f}) &&
                fixture::near(sim::rotation(diagonal.pilot()).xform({0, 1, 0}),
                              {-0.130471f, 0.986752f, 0.096428f}),
            "diagonal and roll share the turn limit");
    require(fixture::near(diagonal.camera.rotation.xform({0, 0, -1}),
                          {0.192538f, 0.323819f, -0.926321f}),
            "camera leads in the rolled ship frame");
}

void pause_lead_checks() {
    auto s = fixture::empty();
    for (const bool escape : {true, false}) {
        s.point({84.f / 720, 0});
        s.step(tick, {});
        const auto camera = s.camera;
        const auto facing = sim::rotation(s.pilot());
        require(!camera.rotation.is_equal_approx(facing), "resume probe must start with lead");
        s.press("pause");
        s.step(0.1, {});
        require(s.paused && s.crosshair() != godot::Vector2{}, "pause keeps the sight");
        require(s.camera.rotation == camera.rotation && s.camera.position == camera.position,
                "pause freezes the camera with lead");
        if (escape)
            s.press("pause");
        else
            s.choose("resume");
        require(!s.paused && s.crosshair() == godot::Vector2{}, "resume centres the sight");
        require(s.camera.rotation.is_equal_approx(facing) && s.camera.position == camera.position,
                "resume clears lead without moving the camera");
        s.step(tick, {});
        require(sim::rotation(s.pilot()) == facing, "turn after resume");
        require(s.camera.rotation.is_equal_approx(facing), "no lead returns after resume");
    }
}

sim::V camera_goal(const sim::Session &s) {
    return sim::vec(s.pilot().position) +
           sim::rotation(s.pilot()).xform(sim::vec(s.spec().camera.offset));
}

sim::Session full_response(float height) {
    auto flight = fixture::empty();
    const godot::Vector2 viewport{height * 16 / 9, height};
    flight.point(game::relative_sight({}, {160, 0}, 1.f / 720, game::sight_limit(viewport, {})));
    flight.fit(game::sight_limit(viewport, {}));
    for (int i = 0; i < 6; ++i)
        flight.step(tick, {});
    const auto yaw = [](sim::V v) { return std::atan2(v.x, -v.z); };
    require(std::abs(yaw(sim::nose(flight.pilot())) - 0.180f) < 0.001f, "ship turn rate at height");
    require(std::abs(yaw(flight.camera.rotation.xform({0, 0, -1})) - 0.391f) < 0.001f,
            "camera lead at height");
    return flight;
}

void camera_lead_checks() {
    auto flight = full_response(720);
    const auto larger = full_response(1080);
    require(fixture::near(flight.aim_direction(), larger.aim_direction()),
            "same ray at both sizes");
    const auto yaw = [](sim::V v) { return std::atan2(v.x, -v.z); };
    const auto view_yaw = [&] { return yaw(flight.camera.rotation.xform({0, 0, -1})); };
    require(yaw(flight.aim_direction()) > view_yaw(), "aim beyond camera centre");
    flight.point({});
    flight.step(0.1, {});
    require(std::abs(yaw(sim::nose(flight.pilot())) - 0.18f) < 0.001f, "centre holds heading");
    require(std::abs(view_yaw() - 0.244f) < 0.001f, "lead decays");

    auto files = fixture::docs();
    auto rig = json::parse(files.at("camera"));
    rig["look_rate"] = 6;
    files["camera"] = rig.dump();
    auto slow = fixture::start(fixture::core(), files);
    slow.point({160.f / 720, 0});
    auto fixed = slow;
    slow.step(0.1, {});
    require(std::abs(yaw(slow.camera.rotation.xform({0, 0, -1})) - 0.316f) < 0.001f,
            "look rate comes from camera.json");
    for (int i = 0; i < 6; ++i)
        fixed.step(tick, {});
    require(fixed.camera.rotation.is_equal_approx(slow.camera.rotation),
            "look rate closes the same gap over the same time");

    auto expected = fixed.camera.position;
    const auto keep = static_cast<float>(std::exp(-fixed.spec().camera.follow_rate * tick));
    for (int i = 0; i < 300; ++i) {
        fixed.step(tick, {});
        const auto goal = camera_goal(fixed);
        expected = goal + (expected - goal) * keep;
    }
    const auto relative = sim::rotation(fixed.pilot()).inverse() * fixed.camera.rotation;
    require(std::abs(yaw(relative.xform({0, 0, -1})) - 0.302f) < 0.001f,
            "bounded ship-relative lead");
    require(fixture::near(fixed.camera.position, expected), "lead does not affect camera position");
}
} // namespace

void camera_checks() {
    auto s = fixture::start();
    require(fixture::near(s.camera.position, camera_goal(s)), "camera starts snapped");
    require(s.camera.rotation.is_equal_approx(sim::rotation(s.pilot())),
            "centred resting alignment");
    const auto old = s.camera.position;
    const auto old_rotation = s.camera.rotation;
    s.step(tick, {sim::V{1, 1, 0}, 1, false});
    const auto goal = camera_goal(s);
    const auto expected = (goal - old) * std::exp(-s.spec().camera.follow_rate * tick);
    require(fixture::near(goal - s.camera.position, expected), "camera gap");
    require(s.camera.rotation != old_rotation, "camera aim changes immediately on turn");

    s.point({160.f / 720, 0});
    s.step(tick, {});
    const auto lead_rotation = s.camera.rotation;
    require(!lead_rotation.is_equal_approx(sim::rotation(s.pilot())),
            "jump probe must start with lead");
    s.pilot().fuel = model::Amount{59};
    s.camera.position += sim::V{3, 0, 0};
    const auto refused = s.camera.position;
    auto no_jump = s;
    s.press("jump");
    require((s.camera.position - refused).length() < 0.001f, "refused jump does not snap");
    require(s.camera.rotation == lead_rotation, "refused jump preserves lead");
    s.step(tick, {});
    no_jump.step(tick, {});
    require(s.camera.rotation == no_jump.camera.rotation,
            "refused jump preserves lead across ticks");
    s.pilot().fuel = model::Amount{60};
    s.press("jump");
    require(fixture::near(s.camera.position, camera_goal(s)), "jump snaps camera");
    require(s.camera.rotation.is_equal_approx(sim::rotation(s.pilot())), "jump clears lead");
    s.point({});
    s.step(tick, {});
    require(s.camera.rotation.is_equal_approx(sim::rotation(s.pilot())),
            "no lead returns after jump");
    s.camera.position += sim::V{5, 0, 0};
    const auto displaced_camera = s.camera.position;
    s.arrive();
    require(s.camera.position == displaced_camera, "arrival does not snap camera");

    for (const float throttle : {1.0f, -1.0f}) {
        auto moving = fixture::start();
        for (int i = 0; i < 600; ++i)
            moving.step(tick, {{}, throttle, false});
        const auto relative = moving.camera.position - sim::vec(moving.pilot().position);
        const auto speed = moving.catalog().ship(moving.pilot().ship_blueprint).max_speed.value;
        const auto excess =
            speed * static_cast<float>(tick) / std::expm1(moving.spec().camera.follow_rate * tick);
        const auto expected_depth = throttle > 0 ? moving.spec().camera.offset.z + excess
                                                 : moving.spec().camera.offset.z - excess;
        require(std::abs(relative.z - expected_depth) < 0.1f, "moving chase camera steady depth");
    }
    camera_lead_checks();
    pause_lead_checks();
}

namespace {
void strafe_checks() {
    auto strafe = fixture::empty();
    const auto &ship = strafe.pilot();
    const auto acceleration = strafe.catalog().ship(ship.ship_blueprint).acceleration.value;
    strafe.step(1, sim::held_intent({"strafe_right", "strafe_down", "thrust"}));
    const auto diagonal = sim::V{1, -1, -1}.normalized() * acceleration;
    require(fixture::near(sim::velocity(ship), diagonal), "three axes share one acceleration");
    strafe.step(1, sim::held_intent({"strafe_left"}));
    require(fixture::near(sim::velocity(ship), diagonal - sim::V{acceleration, 0, 0}),
            "strafing preserves existing drift without drag");
    strafe.pilot().velocity.reset();
    strafe.step(1, {{}, 0, false, {0, 0.5f}});
    require(fixture::near(sim::velocity(ship), {0, acceleration / 2, 0}),
            "partial stick travel does not accelerate at full power");
    const auto limit = strafe.catalog().ship(ship.ship_blueprint).max_speed.value;
    strafe.pilot().velocity = sim::xyz({0, 0, -limit});
    strafe.step(1, sim::held_intent({"strafe_right"}));
    require(sim::velocity(ship).x > 0 && std::abs(sim::velocity(ship).length() - limit) < 1e-3f,
            "strafing at full speed changes direction without exceeding the cap");
}
} // namespace

void motion_checks() {
    cursor_checks();
    strafe_checks();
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
    const std::vector<std::string_view> opposing{"thrust",     "reverse",     "roll_left",
                                                 "roll_right", "strafe_left", "strafe_right",
                                                 "strafe_up",  "strafe_down"};
    const auto intent = sim::held_intent(opposing);
    require(intent.throttle == 0 && intent.turn == sim::V{} && intent.strafe == godot::Vector2{},
            "opposing actions cancel");
    require(sim::signed_axis({"thrust"}, "thrust", "reverse") == 1 &&
                sim::signed_axis({"reverse"}, "thrust", "reverse") == -1,
            "signed held axes");
    const std::vector<std::pair<std::string_view, sim::V>> signs{{"roll_left", {0, 0, 1}},
                                                                 {"roll_right", {0, 0, -1}}};
    for (const auto &[action, expected_turn] : signs) {
        require(sim::held_intent({action}).turn == expected_turn, "both roll signs");
        auto single_turn = fixture::start(galaxy, fixture::docs());
        auto &single_ship = single_turn.pilot();
        const sim::Q base{sim::V{0, 1, 0}, 0.7f};
        single_ship.orientation = model::Attitude{base.x, base.y, base.z, base.w};
        single_turn.step(1.0 / 60, sim::held_intent({action}));
        const auto rotated = sim::rotation(single_ship);
        const auto wanted = (base * sim::Q{expected_turn, bp.turn_rate.value / 60}).normalized();
        require(std::abs(std::abs(rotated.dot(wanted)) - 1) < 1e-5, "local rotation sign and axis");
    }

    cap.step(tick, intent);
    require(sim::velocity(cap.pilot()).length() < bp.max_speed.value, "opposing throttle drags");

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
    const godot::Vector2 screen{1280, 720}, inset{10, 12};
    s.point(game::relative_sight({}, {1000, -1000}, 1.f / 720, game::sight_limit(screen, inset)));
    s.paused = true;
    s.step(1.0, {{}, 1, false});
    require(ship.position.x == position.x && ship.position.y == position.y &&
                ship.position.z == position.z && s.camera.position == camera,
            "paused tick freezes ship and camera");
    s.fit(game::sight_limit({800, 600}, inset));
    const godot::Vector2 corner{390.f / 600, -288.f / 600};
    require(s.crosshair() == corner, "paused resize re-clamps the sight");
    const auto aim = s.aim_direction();
    require(fixture::near(aim, {0.602782f, 0.445132f, -0.662202f}), "paused resize reprojects aim");
    s.point({0.1f, 0.1f});
    require(s.crosshair() == corner && s.aim_direction() == aim, "paused motion changes aim");
    s.paused = false;
    s.quit = true;
    s.point({});
    s.fit({});
    require(s.crosshair() == corner, "quit rejects sight updates");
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
