#include "spec_checks.hpp"
#include "Design/play.hpp"
#include "Domain/json.hpp"
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <tuple>
#include <utility>

using nlohmann::json;
using namespace model;

void check(bool condition) { assert(condition); }

namespace {
int spec_rejected = 0;
void bad(const json &doc, std::initializer_list<std::string> parts, int &rejected) {
    try {
        (void)load_galaxy(doc.dump());
    } catch (const std::invalid_argument &error) {
        const std::string message = error.what();
        check(message.find("core.json") != std::string::npos);
        for (const auto &part : parts)
            check(message.find(part) != std::string::npos);
        ++rejected;
        std::cout << message << '\n';
        return;
    }
    std::abort();
}
void bad_spec(const Documents &files, const Catalog &catalog, const std::string &file,
              std::initializer_list<std::string> parts) {
    try {
        (void)load_spec(files, catalog);
    } catch (const std::invalid_argument &error) {
        const std::string message = error.what();
        check(message.find(file + ".json") != std::string::npos);
        for (const auto &part : parts) {
            if (message.find(part) == std::string::npos) {
                std::cerr << "Missing diagnostic '" << part << "': " << message << '\n';
                std::abort();
            }
        }
        ++spec_rejected;
        std::cout << message << '\n';
        return;
    }
    std::cerr << "Invalid spec fixture admitted: " << file << '\n';
    std::abort();
}

void design_values(const Documents &files, const Catalog &catalog) {
    const auto spec = load_spec(files, catalog);
    const auto &stick = spec.controls.steering;
    check(stick.right == FlightAxis::YAW && stick.up == FlightAxis::PITCH);
    check(stick.neutral_vh == 1.f / 90 && stick.full_vh == 2.f / 9);
    check(spec.controls.actions[0].id.value == "thrust");
    check(spec.controls.actions[0].kind == ActionKind::HOLD);
    check(spec.controls.actions[0].bindings[0].device == InputDevice::KEYBOARD);
    check(spec.controls.actions[0].bindings[0].key == PhysicalKey::KEY_W);
    check(!spec.controls.actions[0].bindings[0].button);
    const auto &fire = spec.controls.actions.at(4);
    check(fire.id.value == "fire");
    check(fire.bindings.at(0).device == InputDevice::MOUSE);
    check(fire.bindings[0].button == MouseButton::LEFT);
    check(!fire.bindings[0].key);
    const auto *aim = action(spec.controls, "steer_aim");
    check(aim && aim->kind == ActionKind::POINT);
    check(aim->bindings[0].relative_vh_per_unit == 1.f / 720);
    check(spec.controls.actions.size() == 16);
    check(spec.controls.strafe_dead_zone == 0.15f);
    check(spec.controls.actions.at(12).bindings.at(1).left_stick == StrafeStickDirection::LEFT);
    check(aim->bindings[1].stick->axes == AimStickAxes::RIGHT);
    check(fire.bindings.at(1).pad_button == PadButton::LEFT_STICK_CLICK);
    check(fire.bindings.at(2).pad_button == PadButton::RIGHT_STICK_CLICK);
    for (const auto *id : {"menu_up", "menu_down", "menu_confirm"}) {
        const auto *row = action(spec.controls, id);
        check(row && row->kind == ActionKind::PRESS && row->bindings.size() == 1);
        check(row->bindings.front().device == InputDevice::XBOX);
    }
    check(spec.tuning.flight.drag_fraction == 0.5f);
    check(spec.tuning.flight.arrival_distance_fraction == 0.1f);
    check(spec.tuning.flight.ship_hit_radius.value == 12);
    check(spec.tuning.flight.muzzle_clearance.value == 2);
    check(spec.tuning.raider_ai.aim_cone == 0.15f && spec.tuning.raider_ai.steering_gain == 4);
    check(spec.camera.offset.x == 0 && spec.camera.offset.y == 14 && spec.camera.offset.z == 48);
    check(spec.camera.fov_degrees == 70 && spec.camera.follow_rate == 6);
    check(spec.camera.look_rate == 12);
    check(spec.hud.message_duration_seconds == 4 && spec.hud.number_decimals == 0);
    check(spec.hud.readouts[0].id.value == "system");
    check(std::string(to_string(spec.hud.readouts[0].anchor)) == "top_left");
    check(spec.hud.readouts[0].text == json::parse(files.at("hud"))["readouts"][0]["text"]);
    check(spec.hud.messages[0].id.value == "welcome" && !spec.hud.messages[0].text.empty());
    check(spec.menus.menus[0].id.value == "pause_menu" && spec.menus.menus[0].title == "Paused");
    check(spec.menus.menus[0].buttons[0].id.value == "resume" &&
          spec.menus.menus[0].buttons[0].label == "Resume");
    check(std::string(to_string(spec.session.hosting_mode)) == "solo" &&
          spec.session.max_players == 1);
    auto wrong_start = files;
    auto session = json::parse(wrong_start.at("session"));
    session["starting_system"] = "scout";
    wrong_start["session"] = session.dump();
    bad_spec(wrong_start, catalog, "session", {"starting_system", "scout"});
}

void numeric_paths(const Documents &files) {
    check(number(files, "flight.drag_fraction") == 0.5);
    check(number(files, "tuning.flight.drag_fraction") == 0.5);
    check(number(files, "raider_ai.aim_cone") == 0.15);
    check(number(files, "camera.offset.y") == 14);
    check(number(files, "camera.far_plane") == 60000);
    check(number(files, "camera.look_rate") == 12);
    check(number(files, "hud.number_decimals") == 0);
    check(number(files, "session.max_players") == 1);
    auto precise = files;
    auto camera = json::parse(precise.at("camera"));
    camera["follow_rate"] = 1811.125001;
    precise["camera"] = camera.dump();
    check(number(precise, "camera.follow_rate") == 1811.125001);
    for (const auto *path :
         {"", "flight.nope", "raider_ai.nope", "camera.nope", "camera.offset.nope",
          "camera.offset.y.nope", "camera.look_rate.bad", "camera.offset", "controls.actions.0",
          "ghost.value", "flight", "camera.", ".camera", "camera..offset", "tuning"}) {
        try {
            (void)number(files, path);
            check(false);
        } catch (const std::invalid_argument &e) {
            check(std::string(e.what()).find(std::string("'") + path + "'") != std::string::npos);
            ++spec_rejected;
            std::cout << e.what() << '\n';
        }
    }
    for (const auto &value : {json(nullptr), json("1"), json(true)}) {
        auto edited = files;
        camera["follow_rate"] = value;
        edited["camera"] = camera.dump();
        try {
            (void)number(edited, "camera.follow_rate");
            check(false);
        } catch (const std::invalid_argument &e) {
            check(std::string(e.what()).find("camera.follow_rate") != std::string::npos);
            ++spec_rejected;
        }
    }
}

void required_list_case(const Documents &files, const Catalog &catalog, int &rejected,
                        const std::string &file, const std::string &pointer,
                        const std::string &slot, const char *value) {
    auto edited = files;
    json root;
    if (file == "core") {
        std::ifstream input("content/Generated/core.json");
        input >> root;
    } else {
        root = json::parse(files.at(file));
    }
    auto &parent = root[json::json_pointer(pointer)];
    if (std::string(value) == "missing")
        parent.erase(slot);
    else
        parent[slot] = json::parse(value);
    const auto path = pointer == "/actions/0" ? "actions[0].bindings"
                      : pointer == "/menus/0" ? "menus[0].buttons"
                                              : slot;
    const auto diagnostic =
        path + (std::string(value) == "[null]" || std::string(value) == "[1]" ? "[0]" : "");
    if (file == "core")
        bad(root, {diagnostic}, rejected);
    else {
        edited[file] = root.dump();
        bad_spec(edited, catalog, file, {diagnostic});
    }
}
void required_lists(const Documents &files, const Catalog &catalog, int &rejected) {
    const std::vector<std::tuple<std::string, std::string, std::string>> lists = {
        {"controls", "", "actions"}, {"controls", "/actions/0", "bindings"},
        {"hud", "", "readouts"},     {"hud", "", "messages"},
        {"menus", "", "menus"},      {"menus", "/menus/0", "buttons"},
        {"core", "", "star_systems"}};
    for (const auto &[file, pointer, slot] : lists)
        for (const auto *value : {"missing", "null", "{}", "[]", "[null]", "[1]"})
            required_list_case(files, catalog, rejected, file, pointer, slot, value);
}
void recursive_object(const Documents &files, const Catalog &catalog, const std::string &file,
                      const json &root, const json &node, const std::string &pointer,
                      const std::string &path);
void recursive_node(const Documents &files, const Catalog &catalog, const std::string &file,
                    const json &root, const json &node, const std::string &pointer,
                    const std::string &path) {
    if (node.is_object())
        recursive_object(files, catalog, file, root, node, pointer, path);
    else if (node.is_array()) {
        for (std::size_t i = 0; i < node.size(); ++i)
            recursive_node(files, catalog, file, root, node[i], pointer + "/" + std::to_string(i),
                           json_read::item(path, i));
    } else {
        for (const auto &value : {json(nullptr), json::object(), json::array(), json(true)}) {
            auto docs = files;
            auto edited = root;
            edited[json::json_pointer(pointer)] = value;
            docs[file] = edited.dump();
            bad_spec(docs, catalog, file, {path});
        }
        auto docs = files;
        auto edited = root;
        edited[json::json_pointer(pointer)] = node.is_number() ? json("1") : json(1);
        docs[file] = edited.dump();
        bad_spec(docs, catalog, file, {path});
    }
}
void recursive_object(const Documents &files, const Catalog &catalog, const std::string &file,
                      const json &root, const json &node, const std::string &pointer,
                      const std::string &path) {
    auto edited = root;
    edited[json::json_pointer(pointer)]["typo"] = 1;
    auto docs = files;
    docs[file] = edited.dump();
    bad_spec(docs, catalog, file, {json_read::field(path, "typo")});
    for (const auto &[key, value] : node.items()) {
        edited = root;
        edited[json::json_pointer(pointer)].erase(key);
        docs[file] = edited.dump();
        bad_spec(docs, catalog, file, {json_read::field(path, key)});
        recursive_node(files, catalog, file, root, value, pointer + "/" + key,
                       json_read::field(path, key));
    }
}
void recursive_design_keys(const Documents &files, const Catalog &catalog) {
    for (const auto &[file, raw] : files) {
        const auto root = json::parse(raw);
        recursive_node(files, catalog, file, root, root, "", "");
        auto edited = files;
        edited.erase(file);
        bad_spec(edited, catalog, file, {"missing"});
        for (const auto *invalid : {"{", "null", "[]", "1", "{\"x\":1e309}"}) {
            edited = files;
            edited[file] = invalid;
            bad_spec(edited, catalog, file, {});
        }
    }
}

void duplicate_ids(const Documents &files, const Catalog &catalog) {
    for (const auto &[file, pointer, path] :
         std::vector<std::tuple<std::string, std::string, std::string>>{
             {"controls", "/actions", "actions"},
             {"hud", "/readouts", "readouts"},
             {"hud", "/messages", "messages"},
             {"menus", "/menus", "menus"},
             {"menus", "/menus/0/buttons", "menus[0].buttons"}}) {
        auto root = json::parse(files.at(file));
        auto &rows = root[json::json_pointer(pointer)];
        const auto index = rows.size();
        const auto id = rows[0]["id"].get<std::string>();
        rows.push_back(rows[0]);
        auto edited = files;
        edited[file] = root.dump();
        bad_spec(edited, catalog, file, {json_read::item(path, index) + ".id", "duplicate", id});
    }
}

void enum_values(const Documents &files, const Catalog &catalog) {
    for (const auto &[file, pointer, path] :
         std::vector<std::tuple<std::string, std::string, std::string>>{
             {"controls", "/steering/right", "steering.right"},
             {"controls", "/steering/up", "steering.up"},
             {"controls", "/actions/1/kind", "actions[1].kind"},
             {"controls", "/actions/9/kind", "actions[9].kind"},
             {"controls", "/actions/12/bindings/1/left_stick",
              "actions[12].bindings[1].left_stick"},
             {"controls", "/actions/4/bindings/2/pad_button", "actions[4].bindings[2].pad_button"},
             {"controls", "/actions/8/bindings/1/stick/axes", "actions[8].bindings[1].stick.axes"},
             {"controls", "/actions/0/bindings/1/trigger/axis",
              "actions[0].bindings[1].trigger.axis"},
             {"controls", "/actions/4/bindings/0/device", "actions[4].bindings[0].device"},
             {"controls", "/actions/1/bindings/0/key", "actions[1].bindings[0].key"},
             {"controls", "/actions/4/bindings/0/button", "actions[4].bindings[0].button"},
             {"hud", "/readouts/1/anchor", "readouts[1].anchor"},
             {"session", "/hosting_mode", "hosting_mode"}}) {
        for (const auto &value :
             {std::string("unknown"), std::string("HOLD"), std::string("hold\0trailing", 13)}) {
            auto edited = files;
            auto root = json::parse(files.at(file));
            root[json::json_pointer(pointer)] = value;
            edited[file] = root.dump();
            bad_spec(edited, catalog, file, {path});
        }
    }
}

void design_numbers(const Documents &files, const Catalog &catalog) {
    for (const auto &[file, key, minimum] : std::vector<std::tuple<std::string, std::string, int>>{
             {"session", "max_players", 1}, {"hud", "number_decimals", 0}}) {
        for (const auto &value : {json(-1), json(1.5), json(1.0), json(int64_t{2147483648}),
                                  json(std::numeric_limits<uint64_t>::max())}) {
            auto edited = files;
            auto root = json::parse(files.at(file));
            root[key] = value;
            edited[file] = root.dump();
            bad_spec(edited, catalog, file, {key});
        }
        for (const auto value : {minimum, INT32_MAX}) {
            auto edited = files;
            auto root = json::parse(files.at(file));
            root[key] = value;
            edited[file] = root.dump();
            const auto loaded = load_spec(edited, catalog);
            check((file == "session" ? loaded.session.max_players : loaded.hud.number_decimals) ==
                  value);
        }
    }
    auto edited = files;
    auto session = json::parse(files.at("session"));
    session["max_players"] = 0;
    edited["session"] = session.dump();
    bad_spec(edited, catalog, "session", {"max_players"});
    for (const auto *key : {"starting_system", "starting_ship_blueprint"}) {
        for (const auto *id : {"ghost", "pulse_laser"}) {
            edited = files;
            session = json::parse(files.at("session"));
            session[key] = id;
            edited["session"] = session.dump();
            bad_spec(edited, catalog, "session", {key, id});
        }
    }
    // Known but wrong-kind system ID in the ship slot; the reverse is tested in main.
    edited = files;
    session = json::parse(files.at("session"));
    session["starting_ship_blueprint"] = "sol";
    edited["session"] = session.dump();
    bad_spec(edited, catalog, "session", {"starting_ship_blueprint", "sol"});
}

void bindings(const Documents &files, const Catalog &catalog) {
    json edited;
    for (const auto &[binding, slot] : std::vector<std::pair<std::string, std::string>>{
             {R"({"device":"keyboard"})", "key"},
             {R"({"device":"mouse"})", "relative_vh_per_unit"},
             {R"({"device":"keyboard","button":"left"})", "key"},
             {R"({"device":"mouse","key":"KeyW"})", "key"},
             {R"({"device":"keyboard","key":"KeyW","button":"left"})", "button"},
             {R"({"device":"mouse","key":"KeyW","button":"left"})", "key"},
             {R"({"device":"keyboard","key":"KeyW","relative_vh_per_unit":1})",
              "relative_vh_per_unit"},
             {R"({"device":"mouse","button":"left","relative_vh_per_unit":1})",
              "relative_vh_per_unit"},
             {R"({"device":"mouse","relative_vh_per_unit":null})", "relative_vh_per_unit"},
             {R"({"device":"mouse","relative_vh_per_unit":0})", "relative_vh_per_unit"},
             {R"({"device":"mouse","relative_vh_per_unit":-1e-50})", "relative_vh_per_unit"},
             {R"({"device":"mouse","relative_vh_per_unit":1e-50})", "relative_vh_per_unit"},
             {R"({"device":"mouse","relative_vh_per_unit":1e39})", "relative_vh_per_unit"},
             {R"({"device":"keyboard","key":"KeyW","button":null})", "button"},
             {R"({"device":"mouse","button":"left","key":null})", "key"}}) {
        edited = files;
        auto root = json::parse(files.at("controls"));
        root["actions"][1]["bindings"][0] = json::parse(binding);
        edited["controls"] = root.dump();
        bad_spec(edited, catalog, "controls", {"actions[1].bindings[0]." + slot});
    }
    for (const auto &[duplicate, path] : std::vector<std::pair<std::string, std::string>>{
             {R"({"actions":[],"actions":[]})", "actions"},
             {R"({"actions":[{"id":"a","id":"b"}]})", "actions[0].id"},
             {R"({"actions":[{"id":"a","bindings":[{}, {"key":"a","key":"b"}]}]})",
              "actions[0].bindings[1].key"}}) {
        edited = files;
        edited["controls"] = duplicate;
        bad_spec(edited, catalog, "controls", {"duplicate", path});
    }
    for (const auto *file : {"tuning", "camera", "hud"}) {
        auto root = json::parse(files.at(file));
        const auto pointer = std::string(file) == "tuning"   ? "/flight/drag_fraction"
                             : std::string(file) == "camera" ? "/far_plane"
                                                             : "/message_duration_seconds";
        root[json::json_pointer(pointer)] = 1e39;
        edited = files;
        edited[file] = root.dump();
        bad_spec(edited, catalog, file, {"float range"});
    }
    // No implicit required documents in number(), and it reads raw doubles, not float fields.
    auto broken = files;
    broken["camera"] = "{";
    try {
        (void)number(broken, "camera.follow_rate");
        check(false);
    } catch (const std::invalid_argument &e) {
        check(std::string(e.what()).find("camera.follow_rate") != std::string::npos);
    }
    auto missing = files;
    missing.erase("camera");
    try {
        (void)number(missing, "camera.follow_rate");
        check(false);
    } catch (const std::invalid_argument &e) {
        check(std::string(e.what()).find("camera.follow_rate") != std::string::npos);
    }
}

void xbox_bindings(const Documents &files, const Catalog &catalog) {
    const std::string pointer = "/actions/1/bindings/0", path = "actions[1].bindings[0]";
    const std::vector<json> payloads = {
        {{"device", "xbox"}, {"pad_button", "right_bumper"}},
        {{"device", "xbox"}, {"left_stick", "up"}},
        {{"device", "xbox"},
         {"stick", {{"axes", "right"}, {"dead_zone", 0.15}, {"full_at", 0.75}}}},
        {{"device", "xbox"}, {"trigger", {{"axis", "left"}, {"threshold", 0.05}}}}};
    for (const auto &payload : payloads) {
        auto edited = files;
        auto root = json::parse(files.at("controls"));
        root[json::json_pointer(pointer)] = payload;
        edited["controls"] = root.dump();
        const auto spec = load_spec(edited, catalog);
        const auto &binding = spec.controls.actions[1].bindings[0];
        check(binding.device == InputDevice::XBOX);
        check(binding.pad_button.has_value() == payload.contains("pad_button"));
        check(binding.left_stick.has_value() == payload.contains("left_stick"));
        check(binding.stick.has_value() == payload.contains("stick"));
        check(binding.trigger.has_value() == payload.contains("trigger"));
        if (binding.stick) {
            check(binding.stick->axes == AimStickAxes::RIGHT);
            check(binding.stick->dead_zone == 0.15f);
            check(binding.stick->full_at == 0.75f);
        }
        if (binding.trigger) {
            check(binding.trigger->axis == TriggerAxis::LEFT);
            check(binding.trigger->threshold == 0.05f);
        }
        recursive_node(edited, catalog, "controls", root, payload, pointer, path);
        for (const auto &other : payloads)
            if (other != payload) {
                root[json::json_pointer(pointer)].update(other);
                edited["controls"] = root.dump();
                bad_spec(edited, catalog, "controls", {path});
                root[json::json_pointer(pointer)] = payload;
            }
        for (const auto *foreign :
             {R"({"key":"KeyW"})", R"({"button":"left"})", R"({"relative_vh_per_unit":0.01})"}) {
            root[json::json_pointer(pointer)].update(json::parse(foreign));
            edited["controls"] = root.dump();
            bad_spec(edited, catalog, "controls", {path});
            root[json::json_pointer(pointer)] = payload;
        }
    }
    for (const auto *button :
         {"left_bumper", "right_bumper", "left_stick_click", "right_stick_click", "face_a",
          "dpad_right", "dpad_up", "dpad_down", "menu"}) {
        auto edited = files;
        auto root = json::parse(files.at("controls"));
        root[json::json_pointer(pointer)] = {{"device", "xbox"}, {"pad_button", button}};
        edited["controls"] = root.dump();
        const auto b = load_spec(edited, catalog).controls.actions[1].bindings[0];
        check(std::string(to_string(*b.pad_button)) == button);
    }
}

void xbox_calibration(const Documents &files, const Catalog &catalog) {
    for (const auto *payload : {R"({"stick":{"axes":"right","dead_zone":0,"full_at":0.6}})",
                                R"({"trigger":{"axis":"right","threshold":0}})"}) {
        auto edited = files;
        auto root = json::parse(files.at("controls"));
        auto binding = json::parse(payload);
        binding["device"] = "xbox";
        root["actions"][1]["bindings"][0] = binding;
        edited["controls"] = root.dump();
        (void)load_spec(edited, catalog);
    }
    for (const auto *payload :
         {R"({"stick":{"axes":"left","dead_zone":0.15,"full_at":0.75}})",
          R"({"stick":{"axes":"right","dead_zone":-0.1,"full_at":0.75}})",
          R"({"stick":{"axes":"right","dead_zone":-1e-50,"full_at":0.75}})",
          R"({"stick":{"axes":"right","dead_zone":0.75,"full_at":0.75}})",
          R"({"stick":{"axes":"right","dead_zone":0.8,"full_at":0.75}})",
          R"({"stick":{"axes":"right","dead_zone":0.15,"full_at":1}})",
          R"({"stick":{"axes":"right","dead_zone":0.15,"full_at":0.999999999}})",
          R"({"stick":{"axes":"right","dead_zone":0.75,"full_at":0.750000001}})",
          R"({"stick":{"axes":"right","dead_zone":0,"full_at":1e-50}})",
          R"({"trigger":{"axis":"middle","threshold":0.05}})",
          R"({"trigger":{"axis":"left","threshold":-0.01}})",
          R"({"trigger":{"axis":"left","threshold":-1e-50}})",
          R"({"trigger":{"axis":"left","threshold":1}})",
          R"({"trigger":{"axis":"left","threshold":0.999999999}})",
          R"({"trigger":{"axis":"left","threshold":1e39}})", R"({"pad_button":"unknown"})",
          R"({})"}) {
        auto edited = files;
        auto root = json::parse(files.at("controls"));
        auto binding = json::parse(payload);
        binding["device"] = "xbox";
        root["actions"][1]["bindings"][0] = binding;
        edited["controls"] = root.dump();
        bad_spec(edited, catalog, "controls", {"actions[1].bindings[0]"});
    }
    for (const auto *payload :
         {R"({"stick":{"axes":"right","dead_zone":0.15,"dead_zone":0.2,"full_at":0.75}})",
          R"({"trigger":{"axis":"left","threshold":0.05,"threshold":0.1}})"}) {
        auto edited = files;
        edited["controls"] = std::string(R"({"actions":[{"bindings":[)") + payload + "]}]}";
        bad_spec(edited, catalog, "controls", {"duplicate", "actions[0].bindings[0]"});
    }
}

} // namespace

void spec_checks(const Documents &files, const Catalog &catalog, int &rejected) {
    design_values(files, catalog);
    numeric_paths(files);
    required_lists(files, catalog, rejected);
    recursive_design_keys(files, catalog);
    duplicate_ids(files, catalog);
    enum_values(files, catalog);
    design_numbers(files, catalog);
    bindings(files, catalog);
    xbox_bindings(files, catalog);
    xbox_calibration(files, catalog);
    std::cout << "spec: six generated roots, required-list matrix, all design levels, bindings, "
                 "duplicates, references, integers and paths passed; "
              << spec_rejected << " invalid fixtures rejected\n";
}
