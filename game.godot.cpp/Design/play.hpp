#pragma once
#include "spec.hpp"
#include <functional>
#include <string>
#include <string_view>

// The action with this ID, or null.
const model::ControlAction *action(const model::ControlScheme &controls, std::string_view id);
void validate_play(const Spec &spec);
void validate_controls(const model::ControlScheme &controls);
std::string render_text(std::string_view text,
                        const std::function<std::string(std::string_view)> &resolve);
