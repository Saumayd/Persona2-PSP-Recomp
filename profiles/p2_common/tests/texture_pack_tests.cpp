#include "p2_texture_pack.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

namespace {

int failures = 0;

void expect(bool condition, const char *what) {
    if (condition) return;
    std::cerr << "texture_pack_tests failed: " << what << '\n';
    ++failures;
}

void write_file(const fs::path &path, const char *data) {
    fs::create_directories(path.parent_path());
    std::ofstream(path) << data;
}

// A PPSSPP pack names its images freely and maps them in textures.ini. Discovery does not decode the image.
std::size_t mapped_textures(const char *title, const char *folder) {
    const fs::path textures = fs::current_path() / "textures";
    write_file(textures / folder / "title.png", "synthetic");
    write_file(textures / folder / "textures.ini", "[hashes]\n0123456789abcdef01234567 = title.png\n");
    p2_psp::gpu::TexturePackManager manager;
    manager.initialize(title, {});
    const std::size_t count = manager.entry_count();
    manager.shutdown();
    fs::remove_all(textures);
    return count;
}

void test_layered_french_addon() {
    const fs::path mods = fs::current_path() / "mods";
    const fs::path base = mods / "308752";
    const fs::path portraits = mods / "451629";
    const fs::path french = mods / "is-hd-fr";

    write_file(base / "UI/Shared.png", "base-shared");
    write_file(base / "UI/Portrait.png", "base-portrait");
    write_file(base / "Text/Menu.png", "base-menu");
    write_file(base / "Text/MaxHPMaxSP.png", "base-hpsp");
    write_file(base / "textures.ini",
        "[hashes]\n"
        "000000000000000000000001 = UI/Shared.png\n"
        "000000000000000000000002 = UI/Portrait.png\n"
        "000000000000000000000003 = Text/Menu.png\n"
        "000000000000000000000004 = Text/MaxHPMaxSP.png\n");

    write_file(portraits / "UI/Portrait.png", "portrait-edit");

    write_file(french / "Text/Menu.png", "fr-menu");
    write_file(french / "Text/MaxHpMaxSP.png", "fr-hpsp");
    write_file(french / "UI/Disclaimer.png", "fr-disclaimer");
    write_file(french / "textures.ini",
        "[hashes]\n"
        "000000000000000000000001 = UI/Shared.png\n"
        "000000000000000000000002 = UI/Portrait.png\n"
        "000000000000000000000011 = UI/Shared.png\n"
        "000000000000000000000012 = UI/Portrait.png\n"
        "000000000000000000000013 = Text/Menu.png\n"
        "000000000000000000000014 = Text/MaxHPMaxSP.png\n"
        "000000000000000000000015 = UI/Disclaimer.png\n"
        "000000000000000000000016 = UI/DoesNotExist.png\n");

    p2_psp::gpu::TexturePackManager manager;
    manager.initialize("Persona 2: Innocent Sin", mods);

    expect(manager.entry_count() == 9u, "missing overlay texture is skipped while valid entries remain");
    expect(manager.mapped_path("000000000000000000000011") == base / "UI/Shared.png",
        "overlay textures.ini resolves base pack images");
    expect(manager.mapped_path("000000000000000000000002") == portraits / "UI/Portrait.png",
        "portrait override stays active when overlay lists the same hash");
    expect(manager.mapped_path("000000000000000000000012") == portraits / "UI/Portrait.png",
        "overlay textures.ini preserves portrait override for new hashes");
    expect(manager.mapped_path("000000000000000000000003") == french / "Text/Menu.png",
        "French overlay replaces base image for existing hash");
    expect(manager.mapped_path("000000000000000000000013") == french / "Text/Menu.png",
        "French overlay maps new hash to translated image");
    expect(fs::equivalent(manager.mapped_path("000000000000000000000004"), french / "Text/MaxHpMaxSP.png") &&
               fs::equivalent(manager.mapped_path("000000000000000000000014"), french / "Text/MaxHpMaxSP.png"),
        "case-mismatched French filenames override base entries");
    expect(manager.mapped_path("000000000000000000000015") == french / "UI/Disclaimer.png",
        "French-only texture is loaded from add-on");
    expect(manager.mapped_path("000000000000000000000016").empty(),
        "missing file in overlay textures.ini is ignored");

    manager.shutdown();
    fs::remove_all(mods);
}

} // namespace

int main() {
    const fs::path previous = fs::current_path();
    const fs::path root = fs::temp_directory_path() / "p2_texture_pack_tests";
    fs::remove_all(root);
    fs::create_directories(root);
    fs::current_path(root);

    expect(mapped_textures("Persona 2: Innocent Sin", "ULUS10584") == 1u, "USA pack folder is read");
    expect(mapped_textures("Persona 2: Innocent Sin", "ULES01557") == 1u, "European pack folder is read");
    expect(mapped_textures("Persona 2: Eternal Punishment", "ULES01557") == 0u,
        "other title ignores the European pack");
    test_layered_french_addon();

    fs::current_path(previous);
    fs::remove_all(root);
    if (failures == 0) std::cout << "texture_pack_tests: OK\n";
    return failures == 0 ? 0 : 1;
}
