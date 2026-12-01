// =============================================================================
//  test_brightness.c - Curvas lineal y gamma (README, seccion 6)
// =============================================================================
#include <stddef.h>
#include "brightness.h"
#include "check.h"
#include "pwm_timing.h"

typedef struct {
    uint32_t brightness_percent;
    uint32_t gamma_permille, gamma_ccr;
    uint32_t linear_permille, linear_ccr;
} CurveRow;

// Tabla de la seccion 6 del README: 1 kHz con f_TIM = 32 MHz (ARR + 1 = 32000).
static const CurveRow README_TABLE[] = {
    {0, 0, 0, 0, 0},
    {20, 29, 928, 200, 6400},
    {40, 133, 4256, 400, 12800},
    {60, 325, 10400, 600, 19200},
    {80, 612, 19584, 800, 25600},
    {100, 1000, 32000, 1000, 32000},
};

static uint32_t ccr_at_1khz(uint32_t duty_permille) {
    PwmTiming t = {0, 0, 0};
    CHECK(pwm_compute_timing(UINT32_C(32000000), 1000, duty_permille, &t));
    CHECK_EQ(31999, t.arr);
    return t.ccr;
}

static void test_readme_table(void) {
    for (size_t i = 0; i < sizeof README_TABLE / sizeof README_TABLE[0]; ++i) {
        const CurveRow* row = &README_TABLE[i];
        const uint32_t gamma = brightness_to_duty_permille(row->brightness_percent, CURVE_GAMMA);
        const uint32_t linear = brightness_to_duty_permille(row->brightness_percent, CURVE_LINEAR);
        CHECK_EQ(row->gamma_permille, gamma);
        CHECK_EQ(row->linear_permille, linear);
        CHECK_EQ(row->gamma_ccr, ccr_at_1khz(gamma));
        CHECK_EQ(row->linear_ccr, ccr_at_1khz(linear));
    }
}

static void test_exact_limits_and_clipping(void) {
    CHECK_EQ(0, brightness_to_duty_permille(0, CURVE_GAMMA));
    CHECK_EQ(1000, brightness_to_duty_permille(100, CURVE_GAMMA));
    CHECK_EQ(1000, brightness_to_duty_permille(101, CURVE_GAMMA));  // fuera de rango: se recorta
    CHECK_EQ(1000, brightness_to_duty_permille(101, CURVE_LINEAR));
    CHECK_EQ(1000, brightness_to_duty_permille(UINT32_MAX, CURVE_LINEAR));
    CHECK_EQ(10, brightness_to_duty_permille(1, CURVE_LINEAR));
    CHECK_EQ(0, brightness_to_duty_permille(1, CURVE_GAMMA));  // 0,004 %: redondea a 0
    CHECK_EQ(990, brightness_to_duty_permille(99, CURVE_LINEAR));
    CHECK_EQ(978, brightness_to_duty_permille(99, CURVE_GAMMA));
    CHECK_EQ(218, brightness_to_duty_permille(50, CURVE_GAMMA));
}

static void test_gamma_is_monotonic_and_below_linear(void) {
    uint32_t previous = 0;
    bool monotonic = true;
    bool below_linear = true;
    for (uint32_t b = 0; b <= 100; ++b) {
        const uint32_t gamma = brightness_to_duty_permille(b, CURVE_GAMMA);
        if (gamma < previous) monotonic = false;
        if (gamma > brightness_to_duty_permille(b, CURVE_LINEAR)) below_linear = false;
        previous = gamma;
    }
    CHECK(monotonic);
    CHECK(below_linear);
}

static void test_button_levels(void) {
    static const uint8_t expected[] = {0, 20, 40, 60, 80, 100};
    CHECK_EQ(6, BRIGHTNESS_LEVEL_COUNT);
    for (int i = 0; i < BRIGHTNESS_LEVEL_COUNT; ++i) {
        CHECK_EQ(expected[i], BRIGHTNESS_LEVELS[i]);
        CHECK(brightness_is_level(expected[i]));
    }
    CHECK(!brightness_is_level(1));
    CHECK(!brightness_is_level(19));
    CHECK(!brightness_is_level(21));
    CHECK(!brightness_is_level(33));  // caso 8 de la simulacion
    CHECK(!brightness_is_level(99));
    CHECK(!brightness_is_level(101));
    CHECK(!brightness_is_level(UINT32_MAX));
}

static void test_curve_names(void) {
    CHECK_STR("linear", brightness_curve_name(CURVE_LINEAR));
    CHECK_STR("gamma 2.2", brightness_curve_name(CURVE_GAMMA));
}

void suite_brightness(void) {
    RUN_TEST(test_readme_table);
    RUN_TEST(test_exact_limits_and_clipping);
    RUN_TEST(test_gamma_is_monotonic_and_below_linear);
    RUN_TEST(test_button_levels);
    RUN_TEST(test_curve_names);
}
