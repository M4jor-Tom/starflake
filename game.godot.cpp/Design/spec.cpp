#include "spec.hpp"
#include "Domain/json.hpp"
#include <algorithm>
#include <set>

namespace {
using namespace json_read;
using namespace model;

void only(const Json &j, const std::string &path, std::initializer_list<std::string_view> keys) {
    object(j, path);
    for (const auto &entry : j.items())
        if (std::find(keys.begin(), keys.end(), entry.key()) == keys.end())
            throw std::invalid_argument(field(path, entry.key()) + ": unknown key '" + entry.key() +
                                        "'");
}
struct DuplicateKeys {
    struct Frame {
        std::string path, key;
        bool object;
        std::size_t index = 0;
        std::set<std::string> keys;
    };
    std::vector<Frame> stack;

    void start(Json::parse_event_t event) {
        const auto path = stack.empty()         ? ""
                          : stack.back().object ? field(stack.back().path, stack.back().key)
                                                : item(stack.back().path, stack.back().index);
        stack.push_back({path, "", event == Json::parse_event_t::object_start, 0, {}});
    }
    void key(Json &value) {
        auto &frame = stack.back();
        frame.key = value.get<std::string>();
        if (!frame.keys.insert(frame.key).second)
            throw std::invalid_argument(field(frame.path, frame.key) + ": duplicate key '" +
                                        frame.key + "'");
    }
    void finish(Json::parse_event_t event) {
        if (event == Json::parse_event_t::object_end || event == Json::parse_event_t::array_end)
            stack.pop_back();
        if (!stack.empty() && !stack.back().object)
            ++stack.back().index;
    }
    bool operator()(int, Json::parse_event_t event, Json &value) {
        using Event = Json::parse_event_t;
        if (event == Event::object_start || event == Event::array_start)
            start(event);
        else if (event == Event::key)
            key(value);
        else
            finish(event);
        return true;
    }
};
Json document(const Documents &files, const std::string &file) {
    const auto found = files.find(file);
    if (found == files.end())
        throw std::invalid_argument("missing document");
    // The default JSON parser overwrites duplicate object keys before validation.
    return Json::parse(found->second, DuplicateKeys{});
}
template <class Build> auto in(const Documents &files, const std::string &file, Build build) {
    try {
        return build(document(files, file));
    } catch (const Json::exception &e) {
        throw std::invalid_argument(file + ".json: " + e.what());
    } catch (const std::invalid_argument &e) {
        throw std::invalid_argument(file + ".json: " + e.what());
    }
}
float scalar(const Json &j, const std::string &key, const std::string &path = "") {
    return json_read::number(required(j, key, path), field(path, key));
}
template <class Enum>
Enum choice(const Json &j, const std::string &key, const std::string &path = "") {
    return enumeration<Enum>(required(j, key, path), field(path, key));
}
template <class T, class Build>
std::vector<T> rows(const Json &j, const std::string &key, const std::string &path, Build build) {
    const auto &list = array(j, key, path);
    std::vector<T> result;
    std::set<std::string> ids;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto slot = item(field(path, key), i);
        object(list[i], slot);
        T row{};
        row.id.value = text(list[i], "id", slot);
        if (!ids.insert(row.id.value).second)
            throw std::invalid_argument(field(slot, "id") + ": duplicate id '" + row.id.value +
                                        "'");
        build(list[i], row, slot);
        result.push_back(std::move(row));
    }
    return result;
}
float motion_gain(const Json &value, const std::string &path) {
    const std::string key = "relative_vh_per_unit";
    const auto slot = field(path, key);
    const auto &gain = required(value, key, path);
    if (real(gain, slot) <= 0)
        throw std::invalid_argument(slot + ": must be positive: " + gain.dump());
    const auto result = json_read::number(gain, slot);
    if (result <= 0)
        throw std::invalid_argument(slot + ": must remain positive as float");
    return result;
}
float fraction(const Json &value, const std::string &key, const std::string &path) {
    const auto slot = field(path, key);
    const auto &raw = required(value, key, path);
    const auto precise = real(raw, slot);
    if (precise < 0 || precise >= 1)
        throw std::invalid_argument(slot + ": must be in [0,1)");
    const auto result = json_read::number(raw, slot);
    if (result < 0 || result >= 1)
        throw std::invalid_argument(slot + ": must remain in [0,1) as float");
    return result;
}
AimStick aim_stick(const Json &value, const std::string &path) {
    only(value, path, {"axes", "dead_zone", "full_at"});
    AimStick result{};
    result.axes = choice<AimStickAxes>(value, "axes", path);
    result.dead_zone = fraction(value, "dead_zone", path);
    result.full_at = fraction(value, "full_at", path);
    if (real(required(value, "dead_zone", path), field(path, "dead_zone")) >=
            real(required(value, "full_at", path), field(path, "full_at")) ||
        result.dead_zone >= result.full_at)
        throw std::invalid_argument(path + ": dead_zone must be below full_at, including as float");
    return result;
}
Trigger trigger(const Json &value, const std::string &path) {
    only(value, path, {"axis", "threshold"});
    return {choice<TriggerAxis>(value, "axis", path), fraction(value, "threshold", path)};
}
Binding xbox_binding(const Json &value, const std::string &path) {
    Binding result{};
    result.device = InputDevice::XBOX;
    only(value, path, {"device", "pad_button", "stick", "trigger", "left_stick"});
    if (value.contains("left_stick"))
        result.left_stick = choice<StrafeStickDirection>(value, "left_stick", path);
    if (value.contains("pad_button"))
        result.pad_button = choice<PadButton>(value, "pad_button", path);
    if (value.contains("stick"))
        result.stick = aim_stick(required(value, "stick", path), field(path, "stick"));
    if (value.contains("trigger"))
        result.trigger = trigger(required(value, "trigger", path), field(path, "trigger"));
    if (value.size() != 2) // device and exactly one of the allowed payloads
        throw std::invalid_argument(field(path, "pad_button") + ", " + field(path, "stick") + ", " +
                                    field(path, "left_stick") + " or " + field(path, "trigger") +
                                    ": exactly one required");
    return result;
}
Binding binding(const Json &value, const std::string &path) {
    Binding result{};
    result.device = choice<InputDevice>(value, "device", path);
    switch (result.device) {
    case InputDevice::KEYBOARD:
        result.key = choice<PhysicalKey>(value, "key", path);
        only(value, path, {"device", "key"});
        break;
    case InputDevice::MOUSE:
        only(value, path, {"device", "button", "relative_vh_per_unit"});
        if (value.contains("button"))
            result.button = choice<MouseButton>(value, "button", path);
        if (value.contains("relative_vh_per_unit"))
            result.relative_vh_per_unit = motion_gain(value, path);
        if (!result.button && !result.relative_vh_per_unit)
            throw std::invalid_argument(field(path, "button") + " or " +
                                        field(path, "relative_vh_per_unit") +
                                        ": required for mouse");
        if (result.button && result.relative_vh_per_unit)
            throw std::invalid_argument(field(path, "relative_vh_per_unit") +
                                        ": forbidden with button");
        break;
    case InputDevice::XBOX:
        return xbox_binding(value, path);
    }
    return result;
}
std::vector<Binding> bindings(const Json &j, const std::string &path) {
    const auto &list = array(j, "bindings", path);
    std::vector<Binding> result;
    for (std::size_t i = 0; i < list.size(); ++i)
        result.push_back(binding(list[i], item(field(path, "bindings"), i)));
    return result;
}
ControlScheme controls(const Json &root) {
    only(root, "", {"steering", "strafe_dead_zone", "actions"});
    ControlScheme result{};
    const std::string path = "steering", root_path;
    const auto &stick = required(root, path, root_path);
    const std::string neutral_key = "neutral_vh";
    only(stick, path, {"right", "up", neutral_key, "full_vh"});
    const auto &neutral = required(stick, neutral_key, path);
    const auto neutral_path = field(path, neutral_key);
    if (real(neutral, neutral_path) < 0)
        throw std::invalid_argument(neutral_path + " must be non-negative: " + neutral.dump());
    result.steering = {choice<FlightAxis>(stick, "right", path),
                       choice<FlightAxis>(stick, "up", path),
                       json_read::number(neutral, neutral_path), scalar(stick, "full_vh", path)};
    result.strafe_dead_zone = fraction(root, "strafe_dead_zone", root_path);
    result.actions = rows<ControlAction>(
        root, "actions", "", [](const Json &j, ControlAction &row, const std::string &path) {
            only(j, path, {"id", "kind", "bindings"});
            row.kind = choice<ActionKind>(j, "kind", path);
            row.bindings = bindings(j, path);
        });
    return result;
}
Tuning tuning(const Json &root) {
    only(root, "", {"flight", "raider_ai"});
    const std::string flight = "flight", raider_ai = "raider_ai", path;
    const auto &f = required(root, flight, path);
    const auto &ai = required(root, raider_ai, path);
    only(f, "flight",
         {"drag_fraction", "arrival_distance_fraction", "ship_hit_radius", "muzzle_clearance"});
    only(ai, "raider_ai", {"aim_cone", "steering_gain"});
    Tuning result{};
    result.flight.drag_fraction = scalar(f, "drag_fraction", "flight");
    result.flight.arrival_distance_fraction = scalar(f, "arrival_distance_fraction", "flight");
    result.flight.ship_hit_radius = Distance{scalar(f, "ship_hit_radius", "flight")};
    result.flight.muzzle_clearance = Distance{scalar(f, "muzzle_clearance", "flight")};
    result.raider_ai.aim_cone = scalar(ai, "aim_cone", "raider_ai");
    result.raider_ai.steering_gain = scalar(ai, "steering_gain", "raider_ai");
    return result;
}
CameraRig camera(const Json &root) {
    only(root, "", {"offset", "fov_degrees", "far_plane", "follow_rate", "look_rate"});
    CameraRig result{};
    const std::string offset_key = "offset", path;
    const auto &offset = required(root, offset_key, path);
    only(offset, "offset", {"x", "y", "z"});
    result.offset = vector(offset, "offset");
    result.fov_degrees = scalar(root, "fov_degrees");
    result.far_plane = Distance{scalar(root, "far_plane")};
    result.follow_rate = scalar(root, "follow_rate");
    result.look_rate = scalar(root, "look_rate");
    return result;
}
Hud hud(const Json &root) {
    only(root, "", {"message_duration_seconds", "number_decimals", "readouts", "messages"});
    Hud result{};
    result.message_duration_seconds = scalar(root, "message_duration_seconds");
    result.number_decimals = integer(required(root, "number_decimals", ""), 0, "number_decimals");
    result.readouts = rows<HudReadout>(root, "readouts", "",
                                       [](const Json &j, HudReadout &row, const std::string &path) {
                                           only(j, path, {"id", "anchor", "text"});
                                           row.anchor = choice<HudAnchor>(j, "anchor", path);
                                           row.text = text(j, "text", path);
                                       });
    result.messages = rows<HudMessage>(root, "messages", "",
                                       [](const Json &j, HudMessage &row, const std::string &path) {
                                           only(j, path, {"id", "text"});
                                           row.text = text(j, "text", path);
                                       });
    return result;
}
MenuSet menus(const Json &root) {
    only(root, "", {"menus"});
    MenuSet result{};
    result.menus =
        rows<Menu>(root, "menus", "", [](const Json &j, Menu &row, const std::string &path) {
            only(j, path, {"id", "title", "buttons"});
            row.title = text(j, "title", path);
            row.buttons = rows<MenuButton>(
                j, "buttons", path, [](const Json &b, MenuButton &button, const std::string &slot) {
                    only(b, slot, {"id", "label"});
                    button.label = text(b, "label", slot);
                });
        });
    return result;
}
SessionRules session(const Json &root, const Catalog &catalog) {
    only(root, "", {"hosting_mode", "max_players", "starting_ship_blueprint", "starting_system"});
    SessionRules result{};
    result.hosting_mode = choice<HostingMode>(root, "hosting_mode");
    result.max_players = integer(required(root, "max_players", ""), 1, "max_players");
    result.starting_ship_blueprint = ShipBlueprintId{text(root, "starting_ship_blueprint", "")};
    result.starting_system = StarSystemId{text(root, "starting_system", "")};
    try {
        (void)catalog.ship(result.starting_ship_blueprint);
    } catch (const std::invalid_argument &e) {
        throw std::invalid_argument(std::string("starting_ship_blueprint: ") + e.what());
    }
    try {
        (void)catalog.system(result.starting_system);
    } catch (const std::invalid_argument &e) {
        throw std::invalid_argument(std::string("starting_system: ") + e.what());
    }
    return result;
}
} // namespace

Spec load_spec(const Documents &files, const Catalog &catalog) {
    return {in(files, "controls", controls),
            in(files, "tuning", tuning),
            in(files, "camera", camera),
            in(files, "hud", hud),
            in(files, "menus", menus),
            in(files, "session", [&](const Json &root) { return session(root, catalog); })};
}

double number(const Documents &files, std::string_view path) {
    try {
        const auto dot = path.find('.');
        const auto first = std::string(path.substr(0, dot));
        const bool tuning = first == "flight" || first == "raider_ai";
        const auto root = document(files, tuning ? "tuning" : first);
        const Json *node = &root;
        std::size_t begin = tuning ? 0 : (dot == path.npos ? path.size() : dot + 1);
        if (begin == path.size())
            throw std::invalid_argument("missing numeric leaf");
        while (begin <= path.size()) {
            const auto end = path.find('.', begin);
            const auto key =
                std::string(path.substr(begin, end == path.npos ? path.npos : end - begin));
            node = &required(*node, key, "");
            if (end == path.npos)
                break;
            begin = end + 1;
        }
        return real(*node, std::string(path));
    } catch (const Json::exception &e) {
        throw std::invalid_argument("unknown slot path '" + std::string(path) + "': " + e.what());
    } catch (const std::invalid_argument &e) {
        throw std::invalid_argument("unknown slot path '" + std::string(path) + "': " + e.what());
    }
}
