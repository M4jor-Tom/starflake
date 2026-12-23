#pragma once
#include "Sim/session.hpp"
#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/label.hpp>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace game {
// The HUD and, on a layer above it, the pause menu: the session's strings as it renders them.
class Overlay {
  public:
    using Buttons = std::vector<std::pair<std::string, godot::Button *>>;

    // Adds the HUD and the hidden pause menu; the caller connects the buttons.
    void build(godot::Node &parent, const model::MenuSet &menus);
    // Shows the session's readouts and message, and the menu while it is paused. Focuses Resume
    // only when the menu opens and drops the focus when it closes.
    void refresh(const sim::Session &s);

    void move_focus(int direction);
    void confirm_focus();

    // The pause menu's buttons by ID, top to bottom.
    const Buttons &buttons() const { return buttons_; }
    const godot::CanvasLayer *menu() const { return menu_; }
    const std::map<model::HudAnchor, godot::Label *> &readouts() const { return readouts_; }
    const godot::Label *message() const { return message_; }
    godot::Vector2 sight_inset() const;
    const godot::Label &sight() const { return *readouts_.at(model::HudAnchor::CENTER); }

  private:
    std::map<model::HudAnchor, godot::Label *> readouts_;
    godot::Label *message_{};
    godot::CanvasLayer *menu_{};
    Buttons buttons_;
};
} // namespace game
