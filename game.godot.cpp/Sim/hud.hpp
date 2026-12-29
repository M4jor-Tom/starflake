#pragma once
#include "Generated/model.hpp"
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sim {
class Session;

// Display-ready prompts keyed by action ID, resolved at the input boundary.
using Labels = std::map<std::string, std::string>;

struct Readout {
    model::HudReadoutId id;
    model::HudAnchor anchor;
    std::string text;
};

// The readouts shown now, in authored order, with one wording of each line that has alternatives.
std::vector<Readout> readouts(const Session &session);
// Fills the placeholders of an authored text; {target_name} names the given system.
std::string render(const Session &session, std::string_view text,
                   const std::optional<model::StarSystemId> &target);
} // namespace sim
