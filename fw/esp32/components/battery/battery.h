// The screen board's battery voltage (IO9, through a 1:2 divider). On USB with no battery it reads the charger's
// output (about 4.2V).
#pragma once

#include <stdbool.h>

bool battery_init(void);
// Volts (0 if it can't read).
float battery_volts(void);
// A rough charge for a LiPo, 0-100, from its voltage.
int battery_percent(float volts);
