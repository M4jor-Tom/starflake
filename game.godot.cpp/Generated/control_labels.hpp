// Generated from design.game/spec/control_labels.yaml.
#pragma once
#include "model.hpp"
#include <stdexcept>
namespace control_labels {
inline constexpr char separator[] = " or ";
inline constexpr char mouse_motion[] = "Mouse";
constexpr const char* caption(model::PhysicalKey input) {
    switch (input) {
    case model::PhysicalKey::KEY_W: return "W";
    case model::PhysicalKey::KEY_S: return "S";
    case model::PhysicalKey::KEY_Q: return "Q";
    case model::PhysicalKey::KEY_E: return "E";
    case model::PhysicalKey::KEY_J: return "J";
    case model::PhysicalKey::KEY_A: return "A";
    case model::PhysicalKey::KEY_D: return "D";
    case model::PhysicalKey::CTRL: return "Ctrl";
    case model::PhysicalKey::SPACE: return "Space";
    case model::PhysicalKey::TAB: return "Tab";
    case model::PhysicalKey::ESCAPE: return "Esc";
    }
    throw std::invalid_argument("unknown control");
}
constexpr const char* caption(model::MouseButton input) {
    switch (input) {
    case model::MouseButton::LEFT: return "click";
    }
    throw std::invalid_argument("unknown control");
}
constexpr const char* caption(model::AimStickAxes input) {
    switch (input) {
    case model::AimStickAxes::RIGHT: return "Right stick";
    }
    throw std::invalid_argument("unknown control");
}
constexpr const char* caption(model::StrafeStickDirection input) {
    switch (input) {
    case model::StrafeStickDirection::LEFT: return "LS left";
    case model::StrafeStickDirection::RIGHT: return "LS right";
    case model::StrafeStickDirection::UP: return "LS up";
    case model::StrafeStickDirection::DOWN: return "LS down";
    }
    throw std::invalid_argument("unknown control");
}
constexpr const char* caption(model::TriggerAxis input) {
    switch (input) {
    case model::TriggerAxis::LEFT: return "LT";
    case model::TriggerAxis::RIGHT: return "RT";
    }
    throw std::invalid_argument("unknown control");
}
constexpr const char* caption(model::PadButton input) {
    switch (input) {
    case model::PadButton::LEFT_BUMPER: return "LB";
    case model::PadButton::RIGHT_BUMPER: return "RB";
    case model::PadButton::LEFT_STICK_CLICK: return "LS click";
    case model::PadButton::RIGHT_STICK_CLICK: return "RS click";
    case model::PadButton::FACE_A: return "A";
    case model::PadButton::DPAD_RIGHT: return "D-pad right";
    case model::PadButton::DPAD_UP: return "D-pad up";
    case model::PadButton::DPAD_DOWN: return "D-pad down";
    case model::PadButton::MENU: return "Menu";
    }
    throw std::invalid_argument("unknown control");
}
} // namespace control_labels
