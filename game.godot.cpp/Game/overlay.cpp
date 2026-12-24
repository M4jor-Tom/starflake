#include "Game/overlay.hpp"
#include "Game/view.hpp"
#include <algorithm>
#include <godot_cpp/classes/center_container.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/variant/color.hpp>
#include <stdexcept>

namespace game {
namespace {
constexpr int margin = 16; // pixels between the HUD and the screen edge
constexpr int hud_layer = 1, menu_layer = 2;

void fill(godot::Control &control) {
    control.set_anchors_and_offsets_preset(godot::Control::PRESET_FULL_RECT,
                                           godot::Control::PRESET_MODE_MINSIZE, margin);
    control.set_mouse_filter(godot::Control::MOUSE_FILTER_IGNORE);
}

godot::Label *label(godot::Node &parent, godot::HorizontalAlignment horizontal,
                    godot::VerticalAlignment vertical) {
    auto *label = add<godot::Label>(parent);
    label->set_horizontal_alignment(horizontal);
    label->set_vertical_alignment(vertical);
    label->set_autowrap_mode(godot::TextServer::AUTOWRAP_WORD_SMART);
    label->set_mouse_filter(godot::Control::MOUSE_FILTER_IGNORE);
    label->add_theme_font_size_override("font_size", 18);
    label->add_theme_constant_override("outline_size", 6);
    label->add_theme_color_override("font_outline_color", godot::Color(0, 0, 0));
    return label;
}

// A label over the whole screen inside the margin; its alignment places the text.
godot::Label *screen(godot::Node &parent, godot::HorizontalAlignment horizontal,
                     godot::VerticalAlignment vertical) {
    auto *out = label(parent, horizontal, vertical);
    fill(*out);
    return out;
}

void show(godot::Label &label, const std::string &text) {
    const auto next = godot::String::utf8(text.c_str());
    if (label.get_text() != next)
        label.set_text(next);
}
} // namespace

void Overlay::build(godot::Node &parent, const model::MenuSet &menus) {
    auto *hud = add<godot::CanvasLayer>(parent);
    hud->set_layer(hud_layer);
    // The message sits centred under the top-left readings, so it never covers them.
    auto *top = add<godot::VBoxContainer>(*hud);
    fill(*top);
    readouts_[model::HudAnchor::TOP_LEFT] =
        label(*top, godot::HORIZONTAL_ALIGNMENT_LEFT, godot::VERTICAL_ALIGNMENT_TOP);
    message_ = label(*top, godot::HORIZONTAL_ALIGNMENT_CENTER, godot::VERTICAL_ALIGNMENT_TOP);
    readouts_[model::HudAnchor::BOTTOM_CENTER] =
        screen(*hud, godot::HORIZONTAL_ALIGNMENT_CENTER, godot::VERTICAL_ALIGNMENT_BOTTOM);
    // Draw the sight above the HUD text when it reaches an edge.
    auto *cursor =
        label(*hud, godot::HORIZONTAL_ALIGNMENT_CENTER, godot::VERTICAL_ALIGNMENT_CENTER);
    cursor->set_autowrap_mode(godot::TextServer::AUTOWRAP_OFF);
    readouts_[model::HudAnchor::CENTER] = cursor;

    const auto pause = std::find_if(menus.menus.begin(), menus.menus.end(),
                                    [](const auto &menu) { return menu.id.value == "pause_menu"; });
    if (pause == menus.menus.end())
        throw std::invalid_argument("menus.json: missing menu 'pause_menu'");
    menu_ = add<godot::CanvasLayer>(parent);
    menu_->set_layer(menu_layer);
    menu_->set_visible(false);
    auto *center = add<godot::CenterContainer>(*menu_);
    center->set_anchors_and_offsets_preset(godot::Control::PRESET_FULL_RECT);
    auto *panel = add<godot::VBoxContainer>(*add<godot::PanelContainer>(*center));
    auto *title = add<godot::Label>(*panel);
    title->set_text(godot::String::utf8(pause->title.c_str()));
    title->set_horizontal_alignment(godot::HORIZONTAL_ALIGNMENT_CENTER);
    for (const auto &row : pause->buttons) {
        auto *button = add<godot::Button>(*panel);
        button->set_name(godot::String::utf8(row.id.value.c_str()));
        button->set_text(godot::String::utf8(row.label.c_str()));
        buttons_.emplace_back(row.id.value, button);
    }
}

void Overlay::move_focus(int direction) {
    const auto &rows = buttons();
    if (rows.empty() || !menu_->is_visible())
        return;
    const auto current = std::find_if(rows.begin(), rows.end(),
                                      [](const auto &row) { return row.second->has_focus(); });
    const int size = static_cast<int>(rows.size());
    const int index = current == rows.end() ? 0 : static_cast<int>(current - rows.begin());
    rows[(index + (direction < 0 ? size - 1 : 1)) % size].second->grab_focus();
}

void Overlay::confirm_focus() {
    if (!menu_->is_visible())
        return;
    for (const auto &[id, button] : buttons())
        if (button->has_focus()) {
            button->emit_signal("pressed");
            return;
        }
}

godot::Vector2 Overlay::sight_inset() const {
    const auto &cursor = sight();
    const float border = cursor.get_theme_constant("outline_size");
    return cursor.get_size() * 0.5f + godot::Vector2{border, border};
}

void Overlay::refresh(const sim::Session &s) {
    std::map<model::HudAnchor, std::string> texts;
    for (const auto &readout : sim::readouts(s)) {
        auto &text = texts[readout.anchor];
        text += (text.empty() ? "" : "\n") + readout.text;
    }
    for (const auto &[anchor, label] : readouts_)
        show(*label, texts[anchor]);
    show(*message_, s.message_text);

    auto *cursor = readouts_.at(model::HudAnchor::CENTER);
    cursor->reset_size();
    const auto screen = cursor->get_viewport()->get_visible_rect();
    cursor->set_position(screen.get_center() + s.crosshair() * screen.size.y -
                         cursor->get_size() * 0.5f);

    if (s.paused == menu_->is_visible())
        return;
    menu_->set_visible(s.paused); // hiding a focused button drops its focus
    if (s.paused)
        for (const auto &[id, button] : buttons())
            if (id == "resume")
                button->grab_focus();
}
} // namespace game
