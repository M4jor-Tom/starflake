#pragma once
#include "Design/play.hpp"
#include "Sim/flight.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <string_view>

namespace sim {
struct Camera {
    V position{};
    Q rotation{0, 0, 0, 1};
};

class Session {
  public:
    Session(Catalog catalog, Spec spec, std::uint32_t seed);

    model::PilotShip &pilot();
    const model::PilotShip &pilot() const;
    model::StarSystemState &system();
    const model::StarSystemState &system() const;
    std::optional<model::StarSystemId> target() const;
    const Catalog &catalog() const;
    const model::CameraRig &camera_rig() const;
    void press(std::string_view action);
    void choose(std::string_view button);
    void arrive();
    void step(double dt, Intent input);

    std::size_t selected{};
    bool paused{}, quit{};
    std::string message_id;
    double message_left{};
    Camera camera;

  private:
    Catalog catalog_;
    Spec spec_;
    model::GalaxyState state_{};
    std::mt19937 rng_;

    void visit(const model::StarSystemId &id);
    void follow(double dt, bool snap);
    void flash(std::string_view id);
};
} // namespace sim
