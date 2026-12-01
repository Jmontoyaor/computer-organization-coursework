// =============================================================================
//  brightness.c - Curvas lineal y gamma
// =============================================================================
#include "brightness.h"
#include <math.h>
#include "pwm_timing.h"

const uint8_t BRIGHTNESS_LEVELS[BRIGHTNESS_LEVEL_COUNT] = {0, 20, 40, 60, 80, 100};

uint32_t brightness_to_duty_permille(uint32_t brightness_percent, BrightnessCurve curve) {
    if (brightness_percent >= 100) return PWM_DUTY_FULL_SCALE;  // limite exacto en 100 %
    if (brightness_percent == 0) return 0;                       // y en 0 %
    if (curve == CURVE_LINEAR) return brightness_percent * 10;

    const float normalized = (float)brightness_percent / 100.0f;
    const float duty = powf(normalized, BRIGHTNESS_GAMMA) * PWM_DUTY_FULL_SCALE;
    return (uint32_t)(duty + 0.5f);
}

const char* brightness_curve_name(BrightnessCurve curve) {
    return curve == CURVE_GAMMA ? "gamma 2.2" : "linear";
}

bool brightness_is_level(uint32_t brightness_percent) {
    for (int i = 0; i < BRIGHTNESS_LEVEL_COUNT; ++i) {
        if (BRIGHTNESS_LEVELS[i] == brightness_percent) return true;
    }
    return false;
}
