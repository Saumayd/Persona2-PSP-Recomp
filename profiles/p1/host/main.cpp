#include "p2_bootstrap.hpp"

int main(int argc, char **argv) {
    const p2_psp::ProfileIdentity identity{
        .id = "p1",
        .title = "Shin Megami Tensei: Persona",
        .disc_id = "ULUS-10432",
        .save_id = "ULUS10432",
        .ram_mb = 64u,
        // sim_hz and skip_install_data copy Persona 2's values until the P1 executable is analysed.
        .sim_hz = 30u,
        .skip_install_data = true,
        .discord_app_id = "", // empty disables Discord Rich Presence
        .discord_large_image = "",
    };
    return p2_psp::run_bootstrap(identity, argc, argv);
}
