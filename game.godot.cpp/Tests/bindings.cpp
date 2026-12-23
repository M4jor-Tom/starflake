#include "Game/bindings.hpp"
#include "Tests/fixture.hpp"
#include "Tests/require.hpp"

void binding_checks() {
    const auto s = fixture::start();
    const auto &controls = s.spec().controls;
    const sim::Labels defaults{{"thrust", "W"},
                               {"reverse", "S"},
                               {"roll_left", "Q"},
                               {"roll_right", "E"},
                               {"fire", "Space or click"},
                               {"next_target", "Tab"},
                               {"jump", "J"},
                               {"pause", "Esc"}};
    require(game::binding_labels(controls, {}) == defaults, "all headless defaults");
    const auto labels = game::binding_labels(controls, {{model::PhysicalKey::KEY_W, "Z"}});
    require(labels.at("thrust") == "Z", "physical layout");
    require(labels.at("fire") == "Space or click", "all alternatives");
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
}
