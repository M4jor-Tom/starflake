#pragma once
#include <stdexcept>
inline void require(bool ok, const char *what) {
    if (!ok)
        throw std::runtime_error(what);
}
