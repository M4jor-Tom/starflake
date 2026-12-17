#pragma once
#include "Design/play.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <string_view>

namespace sim {
class Session {
  public:
    Session(Catalog catalog, Spec spec, std::uint32_t seed);

    model::PilotShip &pilot();
    const model::PilotShip &pilot() const;
    model::StarSystemState &system();
    const model::StarSystemState &system() const;
    std::optional<model::StarSystemId> target() const;
    const Catalog &catalog() const;
    void press(std::string_view action);
    void choose(std::string_view button);
    void arrive();

    std::size_t selected{};
    bool paused{}, quit{};
    std::string message_id;
    double message_left{};

  private:
    Catalog catalog_;
    Spec spec_;
    model::GalaxyState state_{};
    std::mt19937 rng_;

    void visit(const model::StarSystemId &id);
    void flash(std::string_view id);
};
} // namespace sim
