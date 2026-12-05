// Guard task (since 1.10.0, low priority): every 15 s it checks the web server, once a minute it sends the fill
// targets (fill.c). 4 December 2026: the eyes ran, MQTT ran, but the web app stayed unreachable until the power was
// pulled. The task watchdog only watches the radio loop, so nothing restarted the board.
// - a web request that runs longer than 90 s (firmware or photo upload: 10 min) -> restart
// - three failed test requests in a row over the loopback interface (no answer within 10 s) -> restart
// Before the restart the reason goes to RTC memory; after it /api/storage shows it as "reset".
#pragma once
#include <stdbool.h>

void guard_start(void);
const char *guard_reset_note(void);   // "" = the last restart was not the guard's
