#include "p2_texture_pack.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

namespace {

// A PPSSPP pack names its images freely and maps them in textures.ini. Discovery does not decode the image.
std::size_t mapped_textures(const char *title, const char *folder) {
    const fs::path textures = fs::current_path() / "textures";
    fs::create_directories(textures / folder);
    std::ofstream(textures / folder / "title.png") << "synthetic";
    std::ofstream(textures / folder / "textures.ini") << "[hashes]\n0123456789abcdef01234567 = title.png\n";
    p2_psp::gpu::TexturePackManager manager;
    manager.initialize(title, {});
    const std::size_t count = manager.entry_count();
    manager.shutdown();
    fs::remove_all(textures);
    return count;
}

} // namespace

int main() {
    const fs::path previous = fs::current_path();
    const fs::path root = fs::temp_directory_path() / "p2_texture_pack_tests";
    fs::remove_all(root);
    fs::create_directories(root);
    fs::current_path(root);
    int failures = 0;
    const auto expect = [&failures](std::size_t actual, std::size_t expected, const char *what) {
        if (actual == expected) return;
        std::cerr << "texture_pack_tests failed: " << what << '\n';
        ++failures;
    };
    expect(mapped_textures("Persona 2: Innocent Sin", "ULUS10584"), 1u, "USA pack folder is read");
    expect(mapped_textures("Persona 2: Innocent Sin", "ULES01557"), 1u, "European pack folder is read");
    expect(mapped_textures("Persona 2: Eternal Punishment", "ULES01557"), 0u, "other title ignores the European pack");
    fs::current_path(previous);
    fs::remove_all(root);
    return failures;
}
