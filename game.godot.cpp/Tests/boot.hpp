#pragma once
#include "Game/overlay.hpp"
#include "Game/view.hpp"
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace game {
class FlightInput;
// Everything a pause must hold still.
struct Frozen {
    godot::Transform3D ship, camera, spin;
    sim::V velocity{};
    std::vector<std::pair<std::uint64_t, sim::V>> shots;
    double message_left{};
    std::size_t selected{};
    bool operator==(const Frozen &other) const;
};

// The --boot-check run: presses and releases the configured physical inputs through Godot's Input
// singleton on successive physics ticks, and checks the session, the scene and the HUD after every
// tick. Then it pauses, resumes by Escape, the keyboard and the mouse, and quits through the menu.
class Boot {
  public:
    // Runs after a tick's step and view refresh; true once every check has passed and the quit
    // button has quit the session. Throws on the first failed check.
    bool tick(const sim::Session &s, const View &view, const Overlay &overlay,
              const godot::Node3D &root, const FlightInput &input);
    // The pause menu's button handler ran for this button.
    void chose(std::string id) { chosen_.push_back(std::move(id)); }

  private:
    int ticks_{};
    std::set<std::uint64_t> fired_; // every pilot shot seen so far
    std::size_t shots_{};           // pilot shots counted at the last press or release of fire
    float speed_{};
    sim::V position_{};
    godot::Vector2 pad_viewport_{}, pad_sight_{};
    sim::Q facing_{};
    std::size_t selected_{};
    Frozen frozen_;
    std::vector<std::string> chosen_;

    void pad_resume(const sim::Session &s, const View &view, const Overlay &overlay,
                    const FlightInput &input);
    bool pad_menu(const sim::Session &s, const View &view, const Overlay &overlay,
                  const FlightInput &input);
    void pad_resize(const sim::Session &s, const Overlay &overlay, const godot::Node3D &root);
    void thrust(const sim::Session &s, int phase);
    void turn(const sim::Session &s, int phase);
    void fire(const sim::Session &s, int phase);
    void travel(const sim::Session &s, int phase);
    void pause(const sim::Session &s, const View &view, const Overlay &overlay, int phase);
    bool menu(const sim::Session &s, const Overlay &overlay, int phase);
};
namespace boot_check {
void check(bool ok, const std::string &what);
void deliver(const godot::Ref<godot::InputEvent> &event);
void move_mouse(godot::Vector2 delta);
void send(const sim::Session &s, const char *action, bool mouse, bool pressed, bool echo);
const godot::Button &button(const Overlay &overlay, const char *id);
const godot::Control *focus(const godot::Node &root);
Frozen freeze(const sim::Session &s, const View &view);
void closed(const sim::Session &s, const Overlay &overlay, const godot::Node &root,
            const char *how);
void pad_flight(const sim::Session &s, const Overlay &overlay, const FlightInput &input, int tick);
} // namespace boot_check
} // namespace game
