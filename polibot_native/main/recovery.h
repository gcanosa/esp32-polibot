#pragma once

// A forgotten owner password: holding the BOOT button gives the owner accounts the default one again,
// which the panel then makes them replace. Whoever can press it can read the flash anyway.
void recovery_tick(); // a few times a second, from the main loop
