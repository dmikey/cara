// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <map>
#include "cara/native_mac/play_settings.h"

struct TestIni {
    std::map<std::string, std::string> values;
    std::string Get(std::string section, std::string key) const {
        auto i = values.find(section + "." + key);
        return i == values.end() ? "" : i->second;
    }
    void Set(std::string section, std::string key, std::string value) {
        values[section + "." + key] = value;
    }
};

int main() {
    using Cara::MacPreferences::PlaySettings;
    using Cara::MacPreferences::ShaderPrediction;
    TestIni ini;
    assert(PlaySettings::Read(ini).predictive_shaders == ShaderPrediction::Automatic);
    for (auto key : {"true", "1", "auto", "false", "0", "invalid"}) {
        ini.Set("Renderer", "predictive_shaders", key);
        const auto loaded = PlaySettings::Read(ini);
        const bool enabled = std::string(key) == "true" || std::string(key) == "1";
        assert(loaded.UsePredictiveShaders() == enabled);
        assert((loaded.predictive_shaders == ShaderPrediction::Automatic) ==
               (std::string(key) == "auto"));
        TestIni copy;
        loaded.Write(copy);
        assert(PlaySettings::Read(copy) == loaded);
    }
    assert(PlaySettings::Read(ini).render_scale == 1);
    assert(!PlaySettings::Read(ini).custom_textures);
    ini.Set("Renderer", "double_resolution", "true");
    assert(PlaySettings::Read(ini).render_scale == 2);
    for (auto invalid : {"0", "5", "04", "-1", "3x"}) {
        ini.Set("Renderer", "render_scale", invalid);
        assert(PlaySettings::Read(ini).render_scale == 2);
    }
    for (unsigned scale=1; scale<=4; ++scale) {
        for (bool packs : {false,true}) {
            PlaySettings settings;
            settings.render_scale = scale;
            settings.custom_textures = packs;
            settings.Write(ini);
            assert(PlaySettings::Read(ini) == settings);
        }
    }
}
