#pragma once
#include "model.hpp"
#include <cmath>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace json_read {
using Json = nlohmann::json;

inline std::string field(const std::string &path, const std::string &key) {
    return path.empty() ? key : path + "." + key;
}
inline std::string item(const std::string &path, std::size_t index) {
    return path + "[" + std::to_string(index) + "]";
}
inline const Json &object(const Json &j, const std::string &path) {
    if (!j.is_object())
        throw std::invalid_argument(path + ": expected object");
    return j;
}
inline const Json &required(const Json &j, const std::string &key, const std::string &path) {
    object(j, path);
    const auto found = j.find(key);
    if (found == j.end() || found->is_null())
        throw std::invalid_argument(field(path, key) + ": required field");
    return *found;
}
inline std::string string(const Json &j, const std::string &path) {
    if (!j.is_string())
        throw std::invalid_argument(path + ": expected string");
    return j.get<std::string>();
}
inline std::string text(const Json &j, const std::string &key, const std::string &path) {
    return string(required(j, key, path), field(path, key));
}
inline const Json &array(const Json &j, const std::string &key, const std::string &path,
                         bool optional = false) {
    object(j, path);
    const auto found = j.find(key);
    if (optional && (found == j.end() || found->is_null())) {
        static const Json empty = Json::array();
        return empty;
    }
    const auto &list = required(j, key, path);
    const auto slot = field(path, key);
    if (!list.is_array())
        throw std::invalid_argument(slot + ": expected array");
    if (!optional && list.empty())
        throw std::invalid_argument(slot + ": required array is empty");
    return list;
}
inline int32_t integer(const Json &j, int32_t minimum, const std::string &path) {
    // JSON distinguishes unsigned integers; never convert one to signed before checking.
    if (j.is_number_unsigned()) {
        const auto value = j.get<uint64_t>();
        if (value <= INT32_MAX && (minimum <= 0 || value >= static_cast<uint64_t>(minimum)))
            return static_cast<int32_t>(value);
    } else if (j.is_number_integer()) {
        const auto value = j.get<int64_t>();
        if (value >= minimum && value <= INT32_MAX)
            return static_cast<int32_t>(value);
    }
    throw std::invalid_argument(path + ": expected Int32 >= " + std::to_string(minimum));
}
inline double real(const Json &j, const std::string &path) {
    if (!j.is_number())
        throw std::invalid_argument(path + ": expected number");
    const auto value = j.get<double>();
    if (!std::isfinite(value))
        throw std::invalid_argument(path + ": expected finite number");
    return value;
}
inline float number(const Json &j, const std::string &path) {
    const auto value = real(j, path);
    if (std::abs(value) > std::numeric_limits<float>::max())
        throw std::invalid_argument(path + ": outside finite float range");
    return static_cast<float>(value);
}
template <class Enum> Enum enumeration(const Json &j, const std::string &path) {
    const auto value = string(j, path);
    Enum result{};
    if (!model::from_string(value.c_str(), result) || value != model::to_string(result))
        throw std::invalid_argument(path + ": unknown enum " + j.dump());
    return result;
}
template <class Id>
std::vector<Id> references(const Json &j, const std::string &key, const std::string &path) {
    const auto &list = array(j, key, path, true);
    std::vector<Id> result;
    for (std::size_t i = 0; i < list.size(); ++i)
        result.push_back(Id{string(list[i], item(field(path, key), i))});
    return result;
}
inline model::Vector3D vector(const Json &j, const std::string &path) {
    object(j, path);
    model::Vector3D result{};
    result.x = number(required(j, "x", path), field(path, "x"));
    result.y = number(required(j, "y", path), field(path, "y"));
    result.z = number(required(j, "z", path), field(path, "z"));
    return result;
}
} // namespace json_read
