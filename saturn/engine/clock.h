/* Times each call of a pass, for tools/engine.py. */
#pragma once
#include <janus.h>
extern uint32_t part_us[17];
#define GAME_CLOCK(n, call) do { \
    cpu_perf_t perf_; cpu_perf_clear(&perf_); cpu_perf_start(&perf_); call; cpu_perf_stop(&perf_); part_us[n] += cpu_perf_us_get(&perf_); } while (0)
