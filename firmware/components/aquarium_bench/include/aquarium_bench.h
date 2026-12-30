#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

// Runs in app_main. GPIO1 is latched before any peripheral test.
typedef esp_err_t (*bench_command_t)(char command);
void bench_run(const char *board, unsigned idle_ms, const char *help, bench_command_t command);
bool bench_psram_ok(void);
