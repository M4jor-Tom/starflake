#pragma once
#include "Design/play.hpp"
#include "Sim/combat.hpp"
#include "Sim/flight.hpp"
#include "Sim/hud.hpp"
#include <cstddef>
#include <cstdint>
#include <godot_cpp/variant/vector2.hpp>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace sim {
struct Shot {
    std::uint64_t id{};
    model::WeaponBlueprintId weapon;
    bool by_pilot{};
    V origin{}, position{}, velocity{};
};

struct Camera {
    V position{};
    Q rotation{0, 0, 0, 1};
};

// What a raider asks of its flight and guns this tick: idle beyond detection, else chase and shoot.
Intent decide(const model::RaiderShip &raider, const model::PilotShip &pilot,
              const Catalog &catalog, const model::RaiderAiTuning &tuning);

class Session {
  public:
    Session(Catalog catalog, Spec spec, std::uint32_t seed, Labels labels = {});

    model::PilotShip &pilot();
    const model::PilotShip &pilot() const;
    model::StarSystemState &system();
    const model::StarSystemState &system() const;
    std::optional<model::StarSystemId> target() const;
    const Catalog &catalog() const;
    const Spec &spec() const;
    const Labels &labels() const;
    void set_labels(Labels labels);
    void point(godot::Vector2 offset);
    void fit(godot::Vector2 limit);
    // Viewport heights on both axes: x right, y down.
    godot::Vector2 crosshair() const;
    V aim_direction() const;
    void press(std::string_view action);
    void choose(std::string_view button);
    void arrive();
    void step(double dt, Intent input);
    void fire(const model::Ship &ship, const model::ShipBlueprint &blueprint, const std::string &id,
              bool by_pilot, bool held, double dt);

    std::vector<Shot> shots;
    std::vector<V> impacts;
    std::uint64_t next_shot{};

    std::size_t selected{};
    bool paused{}, quit{};
    std::string message_id;
    std::string message_text;
    double message_left{};
    Camera camera;

  private:
    Catalog catalog_;
    Spec spec_;
    model::GalaxyState state_{};
    std::mt19937 rng_;
    Labels labels_;
    std::map<std::pair<std::string, std::size_t>, double> cooldowns_;
    godot::Vector2 cursor_{};
    Q lead_{0, 0, 0, 1};

    enum class Target { none, asteroid, raider, pilot };
    struct Hit {
        Target target{};
        std::size_t index{};
        double fraction{};
    };
    Hit first_hit(const Shot &shot, V step, double limit) const;
    void resolve(double dt);
    void scoop(float dt);
    void update_raiders(double dt);
    void strike(const Hit &hit, model::Amount damage, std::uint64_t shot);
    void drop(model::Vector3D at, model::Amount yield, std::uint64_t shot);

    V local_ray() const;
    V steering() const;
    void resume();
    void visit(const model::StarSystemId &id);
    void follow(double dt, bool snap);
    void flash(std::string_view id, const std::optional<model::StarSystemId> &target);
};
} // namespace sim
