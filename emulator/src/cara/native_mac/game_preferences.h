// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

#include "cara/native_mac/desktop_layout.h"
#include "cara/native_mac/mac_preferences.h"

namespace Cara::MacPreferences {

// A profile is a snapshot of just the settings editable by the Mac player.
// Keep emulator internals and unrelated INI sections in the global file.
inline std::string TitleKey(u64 title) {
    std::ostringstream name;
    name << std::hex << std::setw(16) << std::setfill('0') << title;
    return name.str();
}

inline std::filesystem::path ProfilePath(const std::filesystem::path& global, u64 title) {
    return title ? global.parent_path() / "games" / (TitleKey(title) + ".ini") : global;
}

inline std::string SaveProfile(Model model, u64 title, const Desktop::Arrangement& layout) {
    model.original.clear();
    Ini ini(model.Serialize(JitAvailable()));
    ini.Set("Game", "title", TitleKey(title));
    ini.Set("Layout", "mode", std::to_string(static_cast<int>(layout.mode)));
    ini.Set("Layout", "swapped", layout.swapped ? "1" : "0");
    ini.Set("Layout", "fps", layout.fps ? "1" : "0");
    ini.Set("Layout", "inset", std::to_string(layout.percent));
    ini.Set("Layout", "x", std::to_string(layout.x));
    ini.Set("Layout", "y", std::to_string(layout.y));
    return ini.Text();
}

inline Desktop::Arrangement ReadLayout(const Ini& ini) {
    Desktop::Arrangement a;
    const auto mode = ini.Get("Layout", "mode");
    if (mode == "1") a.mode = Desktop::Mode::Side;
    if (mode == "2") a.mode = Desktop::Mode::Pip;
    a.swapped = ini.Get("Layout", "swapped") == "1";
    a.fps = ini.Get("Layout", "fps") == "1";
    const auto inset = ini.Get("Layout", "inset");
    if (inset == "20") a.percent = 20;
    if (inset == "34") a.percent = 34;
    const auto coordinate = [&](const char* key, double fallback) {
        std::istringstream input(ini.Get("Layout", key));
        double value;
        if (input >> value && input.eof() && value >= 0 && value <= 1)
            return value;
        return fallback;
    };
    a.x = coordinate("x", a.x);
    a.y = coordinate("y", a.y);
    return a;
}

inline bool ValidProfile(const std::string& text, u64 title) {
    if (!title || text.empty()) return false;
    const Ini ini(text);
    if (ini.Get("Game", "title") != TitleKey(title)) return false;
    try {
        const Model model(text);
        ValidateBackend(model.backend, JitAvailable());
        // Reject truncated snapshots and invalid serialized values as a whole.
        const Ini normalized(SaveProfile(model, title, ReadLayout(ini)));
        std::istringstream input(normalized.Text());
        std::string section, line;
        while (std::getline(input, line)) {
            if (line.empty()) continue;
            if (line.front() == '[' && line.back() == ']') {
                section = line.substr(1, line.size() - 2);
                continue;
            }
            const auto eq = line.find('=');
            if (eq == line.npos) return false;
            const auto key = Trim(line.substr(0, eq));
            const auto value = ini.Get(section, key);
            if (section == "Play" && key == "controller_stylus" && value.empty()) continue;
            // Older profiles stored the resolution as a single boolean.
            if (section == "Renderer" && value.empty() &&
                (key == "lcd_color" || key == "smooth_edges" || key == "stereo_sbs" ||
                 key == "render_scale" || key == "custom_textures" || key == "predictive_shaders"))
                continue;
            if (section == "Controls") {
                // Controller packages may serialize their keys in a different order.
                if (value.empty() || !Common::ParamPackage(value).Has("engine")) return false;
            } else if (value != Trim(line.substr(eq + 1))) {
                return false;
            }
        }
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

} // namespace Cara::MacPreferences

