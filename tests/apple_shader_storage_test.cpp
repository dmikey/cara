// SPDX-License-Identifier: GPL-2.0-or-later
#include "../emulator/src/cara/apple_shader_storage.h"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>

int main() {
    namespace fs = std::filesystem;
    using namespace Cara::AppleShaderStorage;
    char pattern[] = "/tmp/cara-shaders-XXXXXX";
    const auto created = mkdtemp(pattern);
    assert(created != nullptr);
    const fs::path root(created);
    const auto cache = root / "cache";
    const auto first = cache / "0004000000055F00.cache.cara-pso1";
    const auto second = cache / "0004000000055f01.cache.native-lut.cara-pso1";
    assert(!Inspect(root).failed && !Inspect(root).files);
    fs::create_directory(cache);
    std::ofstream(first) << "abc";
    std::ofstream(second) << "def";
    std::ofstream(cache / "0004000000055F00.cache.cara-pso1.tmp") << "partial";
    std::ofstream(cache / "0004000000055F00.sav") << "save";
    std::ofstream(cache / "artwork.cara-pso1") << "cover";
    fs::create_directory(cache / "0004000000055F02.cache.cara-pso1");
    fs::create_symlink(cache / "0004000000055F00.sav", cache / "0004000000055F03.cache.cara-pso1");
    const auto summary = Inspect(root.string() + "/");
    assert(!summary.failed && summary.files == 2 && summary.bytes == 6);
    assert(!Inspect(root, true).failed);
    assert(!fs::exists(first) && !fs::exists(second));
    assert(std::distance(fs::directory_iterator(cache), fs::directory_iterator{}) == 5);
    fs::rename(cache, root / "protected");
    fs::create_directory_symlink(root / "protected", cache);
    std::ofstream(first) << "untouched";
    assert(Inspect(root, true).failed && fs::exists(first));
    fs::remove_all(root);
}
