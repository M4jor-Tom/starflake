#pragma once
#include "Generated/model.hpp"
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sim {
class Session;

// What each physical key prints on the player's keyboard layout; letters missing here print as on
// a US layout.
using Labels = std::map<model::PhysicalKey, std::string>;

struct Readout {
    model::HudReadoutId id;
    model::HudAnchor anchor;
    std::string text;
};

// The readouts shown now, in authored order, with one wording of each line that has alternatives.
std::vector<Readout> readouts(const Session &session);
// A key's name on a US layout: its spec name without a "Key" or "Arrow" prefix, so KeyW is W.
std::string us_name(model::PhysicalKey key);
// The inputs bound to an action, in binding order, joined by " or ".
std::string keys(const model::ControlAction &action, const Labels &labels);
// Fills the placeholders of an authored text; {target_name} names the given system.
std::string render(const Session &session, std::string_view text,
                   const std::optional<model::StarSystemId> &target);
} // namespace sim
