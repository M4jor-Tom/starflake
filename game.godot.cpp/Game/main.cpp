#include "Design/play.hpp"
#include "Design/spec.hpp"
#include "Game/boot.hpp"
#include "Game/input.hpp"
#include "Game/overlay.hpp"
#include "Game/view.hpp"
#include "Sim/session.hpp"
#include <climits>
#include <cstdint>
#include <exception>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

using namespace godot;

namespace {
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
} // namespace

class StarflakeMain : public Node3D {
    GDCLASS(StarflakeMain, Node3D)

  protected:
    static void _bind_methods() {}

  private:
    std::optional<sim::Session> session;
    std::optional<model::ControlScheme> bound; // the actions this scene added to InputMap
    game::View view;
    game::Overlay overlay;
    std::optional<game::Boot> boot;
    bool failed = false;
    std::optional<bool> saved_accumulation;
    std::set<Key> fire_keys;
    bool mouse_fire{};

    // No exception crosses back into Godot: the first failure stops the game with exit code 1.
    template <class Run> void guard(Run &&run) {
        try {
            run();
        } catch (const std::exception &error) {
            fail(error.what());
        } catch (...) {
            fail("unknown error");
        }
    }

    void pointer(bool flight) {
        auto *input = Input::get_singleton();
        if (flight && !saved_accumulation) {
            saved_accumulation = input->is_using_accumulated_input();
            input->set_use_accumulated_input(false); // clamp each motion before the next arrives
        } else if (!flight && saved_accumulation) {
            input->set_use_accumulated_input(*saved_accumulation);
            saved_accumulation.reset();
        }
        input->set_mouse_mode(flight ? Input::MOUSE_MODE_CAPTURED : Input::MOUSE_MODE_VISIBLE);
        fire_keys.clear();
        mouse_fire = false;
    }

    void fail(const char *what) {
        failed = true;
        pointer(false);
        set_physics_process(false);
        set_process_unhandled_input(false);
        UtilityFunctions::push_error(String::utf8(what));
        get_tree()->quit(1);
    }

    void point(Vector2 delta) {
        const auto &sight = overlay.sight();
        const float border = sight.get_theme_constant("outline_size");
        const auto inset = sight.get_size() * 0.5f + Vector2{border, border};
        session->point(delta, get_viewport()->get_visible_rect().size, inset);
    }

    void fire_input(const Ref<InputEvent> &event) {
        const bool pressed = event->is_action_pressed("fire");
        if (!pressed && !event->is_action_released("fire"))
            return;
        const Ref<InputEventKey> key = event;
        if (key.is_valid()) {
            if (pressed)
                fire_keys.insert(key->get_physical_keycode());
            else
                fire_keys.erase(key->get_physical_keycode());
        } else if (const Ref<InputEventMouseButton> button = event; button.is_valid()) {
            mouse_fire = pressed;
        }
    }

    void start() {
        auto catalog = load_galaxy(read_json("res://content/Generated/core.json"));
        Documents docs;
        for (const std::string key : {"controls", "tuning", "camera", "hud", "menus", "session"})
            docs.emplace(key, read_json("res://spec/" + key + ".json"));
        auto spec = load_spec(docs, catalog);
        validate_play(spec); // reject a bad scheme before it reaches the global InputMap
        auto labels = game::bind_inputs(spec.controls);
        bound = spec.controls;
        std::random_device seed;
        session.emplace(std::move(catalog), std::move(spec), seed(), std::move(labels));
        view.build(*this, *session);
        overlay.build(*this, session->spec().menus);
        for (const auto &[id, button] : overlay.buttons()) // by ID, never by the shown label
            button->connect(
                "pressed",
                callable_mp(this, &StarflakeMain::choose).bind(String::utf8(id.c_str())));
        overlay.refresh(*session);
        point({});
        pointer(true);
        if (OS::get_singleton()->get_cmdline_user_args().has("--boot-check"))
            boot.emplace();
        set_physics_process(true);
        set_process_unhandled_input(true);
    }

    void pass() {
        boot.reset();
        UtilityFunctions::print("Starflake input: flight fire release");
        UtilityFunctions::print("Starflake menu: focus freeze resume quit");
        UtilityFunctions::print(String("Starflake ready: ") +
                                String::utf8(session->pilot().current_system.value.c_str()));
        get_tree()->quit();
    }

  public:
    void _ready() override {
        set_physics_process(false);
        set_process_unhandled_input(false);
        if (!Engine::get_singleton()->is_editor_hint())
            guard([this] { start(); });
    }

    void _physics_process(double delta) override {
        guard([&] {
            point({});
            auto input = game::held(session->spec().controls);
            input.fire = input.fire && (!fire_keys.empty() || mouse_fire);
            session->step(delta, input);
            view.refresh(*session, session->paused || session->quit ? 0 : delta);
            overlay.refresh(*session);
            if (boot && boot->tick(*session, view, overlay, *this) && !failed)
                pass();
        });
    }

    void _unhandled_input(const Ref<InputEvent> &event) override {
        guard([&] {
            if (session->quit)
                return;
            const bool paused = session->paused;
            const Ref<InputEventMouseMotion> motion = event;
            if (motion.is_valid() && !paused) {
                point(motion->get_relative());
                overlay.refresh(*session);
                return;
            }
            if (!paused && event.is_valid())
                fire_input(event);
            if (!game::dispatch(event, *session))
                return;
            if (paused != session->paused)
                pointer(!session->paused);
            if (!session->paused)
                view.refresh(*session, 0);
            overlay.refresh(*session); // a pause opens or closes the menu at once
        });
    }

    // A pause menu button's pressed signal, bound to the button's ID.
    void choose(const String &id) {
        guard([&] {
            const std::string button = id.utf8().get_data();
            session->choose(button);
            pointer(!session->paused && !session->quit);
            if (!session->paused)
                view.refresh(*session, 0);
            overlay.refresh(*session);
            if (boot)
                boot->chose(button);
            else if (session->quit)
                get_tree()->quit();
        });
    }

    void _exit_tree() override {
        guard([this] {
            if (bound) {
                pointer(false);
                game::unbind_inputs(*bound);
            }
            bound.reset();
        });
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
