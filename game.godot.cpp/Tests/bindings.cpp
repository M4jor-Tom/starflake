#include "Game/bindings.hpp"
#include "Tests/fixture.hpp"
#include "Tests/require.hpp"
#include <array>
#include <cmath>
#include <limits>

namespace {
void sight_checks() {
    const godot::Vector2 viewport{1280, 720}, inset{10, 12};
    const auto limit = game::sight_limit(viewport, inset);
    require(limit.is_equal_approx({630.f / 720, 348.f / 720}), "viewport height limits");
    const auto offset = game::relative_sight({}, {160, -80}, 1.f / 720, limit);
    require(offset.is_equal_approx({2.f / 9, -1.f / 9}), "relative motion units");
    require(game::relative_sight({}, {160, -80}, 1.f / 360, limit).is_equal_approx(offset * 2),
            "authored motion gain");
    const auto edge = game::relative_sight(offset, {10000, -10000}, 1.f / 720, limit);
    require(edge.is_equal_approx({limit.x, -limit.y}), "clip both axes");
    const auto outward = game::relative_sight(edge, {20, 0}, 1.f / 720, limit);
    const auto inward = game::relative_sight(outward, {-20, 0}, 1.f / 720, limit);
    require(inward.is_equal_approx(edge - godot::Vector2{20.f / 720, 0}),
            "discard overshoot per event, not per tick");
    const float inf = std::numeric_limits<float>::infinity();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (const godot::Vector2 invalid : {godot::Vector2{inf, 1}, {1, nan}}) {
        require(game::relative_sight(offset, invalid, 1.f / 720, limit) == offset,
                "ignore nonfinite motion");
        require(game::relative_sight(offset, {}, 1.f / 720, invalid) == offset,
                "ignore nonfinite limits");
        require(game::sight_limit(invalid, inset) == godot::Vector2{}, "invalid viewport");
        require(game::sight_limit(viewport, invalid) == godot::Vector2{}, "invalid inset");
    }
    for (const auto invalid : {inf, nan, 0.f, -1.f})
        require(game::relative_sight(offset, {1, 0}, invalid, limit) == offset,
                "ignore invalid gain");
    require(game::relative_sight(offset, {1, 0}, 1, {-1, 1}) == offset, "negative limit");
    for (const godot::Vector2 unusable :
         {godot::Vector2{0, 720}, {1280, 0}, {-1, 720}, {20, 720}, {1280, 24}})
        require(game::sight_limit(unusable, inset) == godot::Vector2{}, "no room for sight");
    require(game::relative_sight(offset, {1, 0}, 1.f / 720, {}) == godot::Vector2{},
            "zero limits centre the sight");
}
model::AimStick aim_binding() {
    model::AimStick stick{};
    stick.axes = model::AimStickAxes::RIGHT;
    stick.dead_zone = 0.15f;
    stick.full_at = 0.75f;
    return stick;
}
void stick_response_checks() {
    const auto stick = aim_binding();
    const godot::Vector2 limit{0.8f, 0.45f};
    const std::array<float, 6> travel = {0, 0.15f, 0.45f, 0.75f, 0.875f, 1};
    const std::array<float, 6> horizontal = {0, 0, 1.f / 9, 2.f / 9, (0.8f + 2.f / 9) / 2, 0.8f};
    const std::array<float, 6> vertical = {0, 0, 1.f / 9, 2.f / 9, (0.45f + 2.f / 9) / 2, 0.45f};
    for (const float sign : {-1.f, 1.f})
        for (std::size_t i = 0; i < travel.size(); ++i) {
            const auto x = game::stick_sight({sign * travel[i], 0}, stick, 2.f / 9, limit);
            const auto y = game::stick_sight({0, sign * travel[i]}, stick, 2.f / 9, limit);
            require(std::abs(x.x - sign * horizontal[i]) < 1e-5f && x.y == 0,
                    "physical right/left stick breakpoints");
            require(std::abs(y.y - sign * vertical[i]) < 1e-5f && y.x == 0,
                    "physical up/down stick breakpoints");
        }
    for (const float x : {-1.f, 1.f})
        for (const float y : {-1.f, 1.f})
            require(game::stick_sight({x, y}, stick, 2.f / 9, limit)
                        .is_equal_approx({x * 0.45f, y * 0.45f}),
                    "diagonal caps magnitude without stretching to corner");
    require(game::stick_sight({2, -1}, stick, 2.f / 9, limit).is_equal_approx({0.8f, -0.4f}),
            "over-length input retains actual direction");
    require(
        game::stick_sight({0.75f, 0}, stick, 2.f / 9, {0.1f, 0.2f}).is_equal_approx({0.1f, 0}) &&
            game::stick_sight({1, 0}, stick, 2.f / 9, {0.1f, 0.2f}).is_equal_approx({0.1f, 0}),
        "narrow viewport edge below full steering");
    auto tuned = stick;
    tuned.dead_zone = 0;
    tuned.full_at = 0.6f;
    require(game::stick_sight({0.3f, 0}, tuned, 0.3f, limit).is_equal_approx({0.15f, 0}) &&
                game::stick_sight({0.6f, 0}, tuned, 0.3f, limit).is_equal_approx({0.3f, 0}),
            "changed physical calibration and shared full radius");
    require(game::stick_sight({0.1f, 0.1f}, stick, 2.f / 9, limit) == godot::Vector2{} &&
                game::stick_sight({0.15f, 0.15f}, stick, 2.f / 9, limit).length() > 0,
            "dead zone is radial, not per-axis");
    const float huge = std::numeric_limits<float>::max();
    require(
        game::stick_sight({huge, -huge}, stick, 2.f / 9, limit).is_equal_approx({0.45f, -0.45f}),
        "finite large samples retain direction without length overflow");
    float previous = 0;
    for (int i = 0; i <= 1000; ++i) {
        const auto sight = game::stick_sight({i / 1000.f, 0}, stick, 2.f / 9, limit);
        require(sight.x >= previous && sight.x <= 0.8f, "monotone response");
        previous = sight.x;
    }
    for (const float breakpoint : {0.15f, 0.75f, 1.f}) {
        const auto before = game::stick_sight({breakpoint - 1e-5f, 0}, stick, 2.f / 9, limit);
        const auto after = game::stick_sight({breakpoint + 1e-5f, 0}, stick, 2.f / 9, limit);
        require(after.x >= before.x && after.x - before.x < 0.0001f,
                "continuous either side of dead zone, full steering and cap");
    }
}
void analogue_guard_checks() {
    const auto stick = aim_binding();
    const godot::Vector2 limit{0.8f, 0.45f};
    const float inf = std::numeric_limits<float>::infinity();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (const godot::Vector2 invalid : {godot::Vector2{inf, 1}, {1, nan}}) {
        require(game::stick_sight(invalid, stick, 2.f / 9, limit) == godot::Vector2{},
                "invalid stick sample centres sight");
        require(game::stick_sight({1, 0}, stick, 2.f / 9, invalid) == godot::Vector2{},
                "invalid stick limits centre sight");
    }
    for (const godot::Vector2 no_room : {godot::Vector2{}, {0, 1}, {1, 0}, {-1, 1}})
        require(game::stick_sight({1, 0}, stick, 2.f / 9, no_room) == godot::Vector2{},
                "no room keeps stick sight centred");
    for (const float invalid : {0.f, -1.f, inf, nan})
        require(game::stick_sight({1, 0}, stick, invalid, limit) == godot::Vector2{},
                "invalid shared radius");
    for (const auto pair : {godot::Vector2{-0.1f, 0.75f},
                            {0.75f, 0.75f},
                            {0.8f, 0.75f},
                            {0.15f, 1},
                            {nan, 0.75f},
                            {0.15f, inf}}) {
        auto invalid = stick;
        invalid.dead_zone = pair.x;
        invalid.full_at = pair.y;
        require(game::stick_sight({1, 0}, invalid, 2.f / 9, limit) == godot::Vector2{},
                "invalid calibration never divides");
    }
    require(game::trigger_strength(0, 0.05f) == 0 && game::trigger_strength(0.05f, 0.05f) == 0 &&
                game::trigger_strength(1, 0.05f) == 1 &&
                std::abs(game::trigger_strength(0.525f, 0.05f) - 0.5f) < 1e-5f,
            "analogue trigger rest, threshold, midpoint and full");
    require(game::trigger_strength(-1, 0.05f) == 0 && game::trigger_strength(2, 0.05f) == 1 &&
                game::trigger_strength(0.5f, 0) == 0.5f,
            "trigger clamps samples and accepts zero threshold");
    for (const float invalid : {inf, nan})
        require(game::trigger_strength(invalid, 0.05f) == 0, "nonfinite trigger sample");
    for (const float invalid : {-0.01f, 1.f, inf, nan})
        require(game::trigger_strength(1, invalid) == 0, "invalid trigger threshold");
    require(game::trigger_strength(0.049f, 0.05f) == 0 && game::trigger_strength(0.051f, 0.05f) > 0,
            "both sides of trigger threshold");
}
void stick_session_checks() {
    const auto pose = fixture::empty();
    const auto stick = aim_binding();
    const godot::Vector2 limit{0.8f, 0.45f};
    for (const godot::Vector2 raw :
         {godot::Vector2{0.45f, 0}, {0.75f, 0}, {0.875f, 0}, {0.45f, -0.6f}}) {
        auto mouse = pose, pad = pose;
        const auto offset =
            game::stick_sight(raw, stick, pose.spec().controls.steering.full_vh, limit);
        // 75% right is exactly 160 relative units at the shipped mouse gain.
        const auto relative =
            raw == godot::Vector2{0.75f, 0} ? godot::Vector2{160, 0} : offset * 720;
        mouse.point(game::relative_sight({}, relative, 1.f / 720, limit));
        pad.point(offset);
        require(fixture::near(mouse.aim_direction(), pad.aim_direction(), 1e-6f),
                "same pose and offset produce the same immediate ray");
        mouse.step(0.1, {});
        pad.step(0.1, {});
        require(sim::rotation(mouse.pilot()).is_equal_approx(sim::rotation(pad.pilot())) &&
                    mouse.camera.rotation.is_equal_approx(pad.camera.rotation),
                "mouse and stick share steering and camera response");
        require(sim::velocity(pad.pilot()) == sim::V{} &&
                    sim::vec(pad.pilot().position) == sim::V{},
                "stick never introduces thrust");
        const auto heading = sim::rotation(pad.pilot());
        pad.point(game::stick_sight({}, stick, 2.f / 9, limit));
        pad.step(0.1, {});
        require(pad.crosshair() == godot::Vector2{} &&
                    sim::rotation(pad.pilot()).is_equal_approx(heading),
                "neutral release centres sight and stops turning");
    }
    auto moving = pose;
    moving.pilot().velocity = sim::xyz({0, 0, -20});
    moving.point(game::stick_sight({}, stick, 2.f / 9, limit));
    moving.step(0.1, {});
    require(std::abs(sim::velocity(moving.pilot()).length() - 14.f) < 1e-5f,
            "stick release preserves velocity subject to existing drag");
}

} // namespace

void binding_checks() {
    sight_checks();
    stick_response_checks();
    analogue_guard_checks();
    stick_session_checks();
    const auto s = fixture::start();
    const auto &controls = s.spec().controls;
    const sim::Labels defaults{
        {"thrust", "W"},        {"reverse", "S"},      {"roll_left", "Q"},
        {"roll_right", "E"},    {"fire", "click"},     {"next_target", "Tab"},
        {"jump", "J"},          {"pause", "Esc"},      {"steer_aim", "Mouse"},
        {"strafe_left", "A"},   {"strafe_right", "D"}, {"strafe_up", "Space"},
        {"strafe_down", "Ctrl"}};
    require(game::binding_labels(controls, {}) == defaults, "all headless defaults");
    const auto labels = game::binding_labels(controls, {{model::PhysicalKey::KEY_W, "Z"}});
    require(labels.at("thrust") == "Z", "physical layout");
    require(labels.at("fire") == "click", "only left click fires on desktop");
    require(labels.at("jump") == "J", "headless fallback");

    const auto pad = game::pad_labels(controls);
    require(pad.at("fire") == "LS click or RS click", "only active fire alternatives");
    require(pad.at("menu_confirm") == "A", "active confirm label");
    require(pad.at("steer_aim") == "Right stick", "point binding label");
    require(pad.at("jump") == "D-pad up", "active jump label");
    require(pad.at("strafe_left") == "LS left" && pad.at("strafe_right") == "LS right" &&
                pad.at("strafe_up") == "LS up" && pad.at("strafe_down") == "LS down",
            "left stick directions are distinct from stick clicks");
    require(pad.at("thrust") == "RT" && pad.at("reverse") == "LT" && pad.at("roll_left") == "LB" &&
                pad.at("roll_right") == "RB" && pad.at("pause") == "Menu" &&
                pad.at("next_target") == "D-pad right",
            "all flight pad labels");

    auto files = fixture::docs();
    auto modified = nlohmann::json::parse(files.at("controls"));
    for (auto &action : modified["actions"])
        if (action.at("id") == "jump")
            action["bindings"][0]["key"] = "KeyQ";
        else if (action.at("id") == "roll_left")
            action["bindings"][0]["key"] = "KeyJ";
    std::swap(modified["actions"][0]["bindings"][1]["trigger"],
              modified["actions"][1]["bindings"][1]["trigger"]);
    files["controls"] = modified.dump();
    const auto rebound = fixture::start(fixture::core(), files);
    const auto swapped = game::pad_labels(rebound.spec().controls);
    require(swapped.at("thrust") == "LT" && swapped.at("reverse") == "RT",
            "captions follow the physical trigger after rebinding");
    const auto azerty =
        game::binding_labels(rebound.spec().controls,
                             {{model::PhysicalKey::KEY_Q, "A"}, {model::PhysicalKey::KEY_W, "Z"}});
    require(azerty.at("jump") == "A" && azerty.at("roll_left") == "J",
            "rebound flight actions resolve their own layout labels");
    require(azerty.at("thrust") == "Z" && azerty.at("reverse") == "S",
            "layout letters and missing-key fallback");
    require(game::binding_labels(rebound.spec().controls, {}).at("jump") == "Q",
            "modified jump headless fallback");
    auto alternate = controls;
    for (auto &row : alternate.actions)
        if (row.id.value == "fire")
            row.bindings.push_back(action(controls, "thrust")->bindings.front());
    require(game::binding_labels(alternate, {}).at("fire") == "click or W", "all alternatives");
}
