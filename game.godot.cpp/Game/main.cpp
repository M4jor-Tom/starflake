#include "Design/play.hpp"
#include "Design/spec.hpp"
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
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#ifdef STARFLAKE_BOOT_CHECKS
#include "Tests/boot.hpp"
#include <godot_cpp/classes/os.hpp>
#endif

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
#ifdef STARFLAKE_BOOT_CHECKS
    std::optional<game::Boot> boot;
#endif
    bool failed = false;
    bool captured = false;
    game::FlightInput flight_input;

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

    void fail(const char *what) {
        failed = true;
        flight_input.capture(false);
        set_physics_process(false);
        set_process_unhandled_input(false);
        set_process_input(false);
        UtilityFunctions::push_error(String::utf8(what));
        get_tree()->quit(1);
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
        flight_input.resize(*session, get_viewport()->get_visible_rect().size,
                            overlay.sight_inset());
        refresh_input();
        Input::get_singleton()->connect("joy_connection_changed",
                                        callable_mp(this, &StarflakeMain::joy_connection_changed));
#ifdef STARFLAKE_BOOT_CHECKS
        if (OS::get_singleton()->get_cmdline_user_args().has("--boot-check"))
            boot.emplace();
#endif
        set_physics_process(true);
        set_process_unhandled_input(true);
        set_process_input(true);
    }

    void refresh_input() {
        const bool flight = !session->paused && !session->quit;
        if (captured != flight) {
            captured = flight;
            flight_input.capture(flight);
        }
        if (!session->paused && !session->quit)
            view.refresh(*session, 0);
        overlay.refresh(*session);
    }

    void joy_connection_changed(int device, bool connected) {
        if (connected || failed || !session)
            return;
        guard([&] {
            flight_input.disconnected(device, *session);
            if (!session->paused)
                view.refresh(*session, 0);
            overlay.refresh(*session);
        });
    }

#ifdef STARFLAKE_BOOT_CHECKS
    void pass() {
        boot.reset();
        UtilityFunctions::print("Starflake input: flight fire release");
        UtilityFunctions::print("Starflake menu: focus freeze resume quit");
        UtilityFunctions::print(String("Starflake ready: ") +
                                String::utf8(session->pilot().current_system.value.c_str()));
        get_tree()->quit();
    }
#endif

  public:
    void _ready() override {
        set_physics_process(false);
        set_process_unhandled_input(false);
        set_process_input(false);
        if (!Engine::get_singleton()->is_editor_hint())
            guard([this] { start(); });
    }

    void _physics_process(double delta) override {
        guard([&] {
            flight_input.resize(*session, get_viewport()->get_visible_rect().size,
                                overlay.sight_inset());
            session->step(delta, flight_input.sample(session->spec().controls));
            view.refresh(*session, session->paused || session->quit ? 0 : delta);
            overlay.refresh(*session);
#ifdef STARFLAKE_BOOT_CHECKS
            if (boot && boot->tick(*session, view, overlay, *this, flight_input) && !failed)
                pass();
#endif
        });
    }

    void _input(const Ref<InputEvent> &event) override {
        if (failed || !session)
            return;
        guard([&] {
            if (session->paused && flight_input.menu_event(event, *session, overlay)) {
                get_viewport()->set_input_as_handled();
                refresh_input();
            }
        });
    }

    void _unhandled_input(const Ref<InputEvent> &event) override {
        if (failed || !session)
            return;
        guard([&] {
            if (!flight_input.event(event, *session, get_viewport()->get_visible_rect().size,
                                    overlay.sight_inset()))
                return;
            refresh_input(); // a pause opens or closes the menu at once
        });
    }

    // A pause menu button's pressed signal, bound to the button's ID.
    void choose(const String &id) {
        if (failed || !session)
            return;
        guard([&] {
            const std::string button = id.utf8().get_data();
            session->choose(button);
            refresh_input();
#ifdef STARFLAKE_BOOT_CHECKS
            if (boot) {
                boot->chose(button);
                return;
            }
#endif
            if (session->quit)
                get_tree()->quit();
        });
    }

    void _exit_tree() override {
        guard([this] {
            auto *input = Input::get_singleton();
            const auto callback = callable_mp(this, &StarflakeMain::joy_connection_changed);
            if (input->is_connected("joy_connection_changed", callback))
                input->disconnect("joy_connection_changed", callback);
            if (bound) {
                flight_input.capture(false);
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
