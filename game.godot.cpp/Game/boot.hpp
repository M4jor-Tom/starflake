#pragma once
#include "Game/view.hpp"
#include <cstddef>
#include <cstdint>
#include <set>

namespace game {
// The --boot-check run: presses and releases the configured physical inputs through Godot's Input
// singleton on successive physics ticks, and checks the session and the scene after every tick.
class Boot {
  public:
    // Runs after a tick's step and view refresh; true once every check has passed. Throws on the
    // first failed check.
    bool tick(const sim::Session &s, const View &view, const godot::Node3D &root);

  private:
    int ticks_{};
    std::set<std::uint64_t> fired_; // every pilot shot seen so far
    std::size_t shots_{};           // pilot shots counted at the last press or release of fire
    float speed_{};
    sim::V position_{};
    sim::Q facing_{};

    void thrust(const sim::Session &s, int phase);
    void turn(const sim::Session &s, int phase);
    void fire(const sim::Session &s, int phase);
};
} // namespace game
