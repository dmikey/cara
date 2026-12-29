// SPDX-License-Identifier: GPL-2.0-or-later
// Local RetroAchievements game identity probe. No service or emulator session.
#include <stdio.h>
#include "rc_consoles.h"
#include "rc_hash.h"

static void RC_CCONV report_error(const char *message, const rc_hash_iterator_t *iterator) {
    (void)iterator;
    fprintf(stderr, "%s\n", message);
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: retro_3ds <unpacked 3DS game>\n");
        return 2;
    }

    const unsigned console = RC_CONSOLE_NINTENDO_3DS;
    const rc_memory_regions_t *regions = rc_console_memory_regions(console);
    rc_hash_iterator_t iterator;
    char hash[33] = {0};
    rc_hash_initialize_iterator(&iterator, argv[1], NULL, 0);
    iterator.callbacks.error_message = report_error;
    const int identified = rc_hash_generate(hash, console, &iterator);
    rc_hash_destroy_iterator(&iterator);
    if (!identified || !hash[0]) {
        fprintf(stderr, "No 3DS hash generated. Use a readable, decrypted game file.\n");
        return 1;
    }
    printf("{\"console_id\":%u,\"memory_regions\":%u,\"game_hash\":\"%s\"}\n",
           console, regions ? (unsigned)regions->num_regions : 0, hash);
    return 0;
}
