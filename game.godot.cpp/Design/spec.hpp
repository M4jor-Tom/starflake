#pragma once
#include "Domain/catalog.hpp"
#include <map>
#include <string>
#include <string_view>

using Documents = std::map<std::string, std::string>;

struct Spec {
    model::ControlScheme controls;
    model::Tuning tuning;
    model::CameraRig camera;
    model::Hud hud;
    model::MenuSet menus;
    model::SessionRules session;
};

Spec load_spec(const Documents &files, const Catalog &catalog);
double number(const Documents &files, std::string_view path);
