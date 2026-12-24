#include "pc_pwm_duty.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    int16_t buf[1] = {0};
    assert(SPK_HZ * SPK_QUANTUM == 26000000);
    for (unsigned level = 1; level <= 4; level++) {
        unsigned last = SPK_PERIOD;
        for (int x = -32768; x <= 32767; x++) {
            buf[0] = (int16_t)x;
            unsigned c = pc_compare(buf, 1, SPK_RAMP, level);
            assert(c <= last && c >= 30 && c <= 620);
            if (!x)
                assert(c == SPK_CENTER);
            if (x > -32768) {
                int16_t opposite = (int16_t)-x;
                assert(c + pc_compare(&opposite, 1, SPK_RAMP, level) == SPK_PERIOD);
            }
            last = c;
        }
        for (unsigned i = 0; i < SPK_RAMP; i++) {
            unsigned c = pc_compare(buf, 1, i, level);
            assert(c == pc_compare(buf, 1, 2 * SPK_RAMP - i, level));
            assert(c >= SPK_CENTER && c <= SPK_PERIOD - SPK_MIN);
            if (i) {
                unsigned prev = pc_compare(buf, 1, i - 1, level);
                assert(c <= prev && prev - c <= 1);
            }
            if (i >= SPK_CURVE - 1)
                assert(c == SPK_CENTER);
            if (i < 8)
                assert(c == SPK_PERIOD - SPK_MIN);
        }
    }
    puts("PASS 4 x 65536 PCM values, polarity, clipping, ramps, clock");
}
