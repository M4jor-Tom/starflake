#include "Design/spec.hpp"
#include "Sim/session.hpp"
#include <climits>
#include <cstdint>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>

using namespace godot;

std::string read_json(const std::string &path) {
    auto f = FileAccess::open(String::utf8(path.c_str()), FileAccess::READ);
    if (f.is_null())
        throw std::runtime_error(path + ": cannot open");
    const auto size = f->get_length();
    if (size == 0 || size > INT64_MAX)
        throw std::runtime_error(path + ": invalid length");
    auto bytes = f->get_buffer(static_cast<int64_t>(size));
    if (bytes.size() != static_cast<int64_t>(size))
        throw std::runtime_error(path + ": short read");
    return {reinterpret_cast<const char *>(bytes.ptr()), static_cast<size_t>(size)};
}

class StarflakeMain : public Label {
    GDCLASS(StarflakeMain, Label)

  protected:
    static void _bind_methods() {}

  private:
    String ready_id;
    uint64_t initial_frame = 0;
    std::optional<sim::Session> session;

  public:
    void _ready() override {
        set_process(false);
        if (Engine::get_singleton()->is_editor_hint())
            return;
        try {
            const auto catalog = load_galaxy(read_json("res://content/Generated/core.json"));
            Documents docs;
            for (const std::string key :
                 {"controls", "tuning", "camera", "hud", "menus", "session"})
                docs.emplace(key, read_json("res://spec/" + key + ".json"));
            auto spec = load_spec(docs, catalog);
            std::random_device seed;
            session.emplace(std::move(catalog), std::move(spec), seed());
            const auto &system = session->catalog().system(session->pilot().current_system);
            set_text(String("Starflake\n") + String::utf8(system.name.c_str()));
            if (OS::get_singleton()->get_cmdline_user_args().has("--boot-check")) {
                ready_id = String::utf8(session->pilot().current_system.value.c_str());
                initial_frame = Engine::get_singleton()->get_process_frames();
                set_process(true);
            }
        } catch (const std::exception &error) {
            UtilityFunctions::push_error(String::utf8(error.what()));
            get_tree()->quit(1);
        }
    }

    void _process(double) override {
        if (Engine::get_singleton()->get_process_frames() <= initial_frame + 1)
            return;
        set_process(false);
        UtilityFunctions::print(String("Starflake ready: ") + ready_id);
        get_tree()->quit();
    }
};

extern "C" GDExtensionBool GDE_EXPORT starflake_init(GDExtensionInterfaceGetProcAddress proc,
                                                     GDExtensionClassLibraryPtr lib,
                                                     GDExtensionInitialization *init) {
    GDExtensionBinding::InitObject entry(proc, lib, init);
    entry.register_initializer([](ModuleInitializationLevel level) {
        if (level == MODULE_INITIALIZATION_LEVEL_SCENE) {
            GDREGISTER_CLASS(StarflakeMain);
        }
    });
    entry.register_terminator([](ModuleInitializationLevel) {});
    entry.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
    return entry.init();
}
