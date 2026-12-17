#pragma once
#include "Generated/model.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace sim {
inline bool ready(double &remaining, float rate, bool held, double dt) {
    if (rate <= 0) {
        remaining = 0;
        return false;
    }
    const double tolerance = std::numeric_limits<double>::epsilon() * std::max(1.0, 1.0 / rate) * 8;
    const bool fire = held && remaining <= tolerance;
    if (fire)
        remaining += 1.0 / rate;
    remaining = held ? remaining - dt : std::max(remaining - dt, 0.0);
    return fire;
}
inline void damage(model::Amount &hp, model::Amount hit) {
    hp.value = std::max(0.0f, hp.value - hit.value);
}
} // namespace sim
