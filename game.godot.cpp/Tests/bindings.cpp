#include "Game/bindings.hpp"
#include "Tests/fixture.hpp"
#include "Tests/require.hpp"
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
} // namespace

void binding_checks() {
    sight_checks();
    const auto s = fixture::start();
    const auto &controls = s.spec().controls;
    const sim::Labels defaults{{"thrust", "W"},     {"reverse", "S"},  {"roll_left", "Q"},
                               {"roll_right", "E"}, {"fire", "click"}, {"next_target", "Tab"},
                               {"jump", "J"},       {"pause", "Esc"},  {"steer_aim", "Mouse"}};
    require(game::binding_labels(controls, {}) == defaults, "all headless defaults");
    const auto labels = game::binding_labels(controls, {{model::PhysicalKey::KEY_W, "Z"}});
    require(labels.at("thrust") == "Z", "physical layout");
    require(labels.at("fire") == "click", "only left click fires on desktop");
    require(labels.at("jump") == "J", "headless fallback");

    auto files = fixture::docs();
    auto modified = nlohmann::json::parse(files.at("controls"));
    for (auto &action : modified["actions"])
        if (action.at("id") == "jump")
            action["bindings"] = nlohmann::json::array({{{"device", "keyboard"}, {"key", "KeyQ"}}});
    files["controls"] = modified.dump();
    const auto rebound = fixture::start(fixture::core(), files);
    const auto azerty =
        game::binding_labels(rebound.spec().controls,
                             {{model::PhysicalKey::KEY_Q, "A"}, {model::PhysicalKey::KEY_W, "Z"}});
    require(azerty.at("jump") == "A" && azerty.at("roll_left") == "A",
            "modified jump uses its layout label, including a shared physical key");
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
