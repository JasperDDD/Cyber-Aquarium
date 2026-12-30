#pragma once
#include <stdbool.h>
#include <stdint.h>

// R0.9 and R1.0 BAT2+. Call once at the start of app_main. Zero disables idle power-off.
// Optional hooks run on the polling task, before the latch is released.
typedef void (*aquarium_power_hook_t)(void);
void aquarium_power_start(uint32_t idle_ms, aquarium_power_hook_t click,
                          aquarium_power_hook_t before_off);
// Optional hook fired when SW1 has been held >= 2 s (ready to release to power off).
void aquarium_power_set_release_hook(aquarium_power_hook_t on_release_to_stop);

// Instantaneous pad readback for diagnostics. Gesture handling stays in key_task.
bool aquarium_power_held(void);
bool aquarium_power_key_up(void);
