#include <assert.h>
#include <stdio.h>
#include "key.h"

static void sample(power_key_t *key, uint32_t now, bool pressed, key_event_t event)
{
    assert(power_key_step(key, now, pressed) == event);
}

int main(void)
{
    power_key_t k = {0};
    sample(&k, 0, true, KEY_NONE);
    sample(&k, 4000, true, KEY_NONE);      // Held through boot or USB flashing
    sample(&k, 5100, false, KEY_NONE);
    sample(&k, 5130, false, KEY_NONE);
    assert(k.armed);
    sample(&k, 5200, true, KEY_NONE);
    sample(&k, 5210, false, KEY_NONE);      // Contact bounce
    sample(&k, 5250, false, KEY_NONE);
    sample(&k, 5300, true, KEY_NONE);
    sample(&k, 5330, true, KEY_NONE);
    sample(&k, 5450, false, KEY_NONE);
    sample(&k, 5480, false, KEY_CLICK);
    sample(&k, 5600, true, KEY_NONE);
    sample(&k, 5630, true, KEY_NONE);
    sample(&k, 7629, true, KEY_NONE);
    sample(&k, 7630, true, KEY_RELEASE_TO_STOP);
    sample(&k, 8000, true, KEY_NONE);
    sample(&k, 8200, false, KEY_NONE);
    sample(&k, 8230, false, KEY_STOP);
    sample(&k, 8270, false, KEY_NONE);
    k = (power_key_t){.timeout_ms=60000};
    sample(&k, 0, false, KEY_NONE);
    sample(&k, 30, false, KEY_NONE);
    sample(&k, 60029, false, KEY_NONE);
    sample(&k, 60030, true, KEY_NONE);
    sample(&k, 60060, true, KEY_NONE);
    sample(&k, 60100, false, KEY_NONE);
    sample(&k, 60130, false, KEY_CLICK);
    sample(&k, 120129, false, KEY_NONE);
    sample(&k, 120130, false, KEY_STOP);
    k = (power_key_t){0};
    sample(&k, 0, false, KEY_NONE);
    sample(&k, 40, false, KEY_NONE);
    sample(&k, UINT32_MAX-1000, false, KEY_NONE); // Tank stays on
    sample(&k, UINT32_MAX-500, true, KEY_NONE);
    sample(&k, UINT32_MAX-470, true, KEY_NONE);
    sample(&k, 1530, true, KEY_RELEASE_TO_STOP);
    sample(&k, 1540, false, KEY_NONE);
    sample(&k, 1570, false, KEY_STOP);
    puts("PASS boot, debounce, short, long, release, idle, counter wrap");
}
