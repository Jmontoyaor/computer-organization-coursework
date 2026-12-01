// =============================================================================
//  test_pwm_timing.c - PSC / ARR / CCR (README, seccion 5)
// =============================================================================
#include <stddef.h>
#include "check.h"
#include "pwm_timing.h"

#define F_TIM_HZ UINT32_C(32000000)  // TIM3 con SYSCLK = 32 MHz y APB1 /1

typedef struct {
    uint32_t frequency_hz;
    uint32_t duty_permille;
    uint32_t psc, arr, ccr;
    uint32_t actual_mhz;  // frecuencia que reporta status, en milihercios
} TimingRow;

// Tabla de la seccion 5 del README.
static const TimingRow README_TABLE[] = {
    {500, 500, 0, 63999, 32000, 500000},
    {1000, 250, 0, 31999, 8000, 1000000},
    {1000, 500, 0, 31999, 16000, 1000000},
    {25000, 250, 0, 1279, 320, 25000000},
    {100000, 500, 0, 319, 160, 100000000},
    {1, 500, 488, 65439, 32720, 1000},  // 0,99998 Hz: status imprime 1.000 Hz
};

static void test_readme_table(void) {
    for (size_t i = 0; i < sizeof README_TABLE / sizeof README_TABLE[0]; ++i) {
        const TimingRow* row = &README_TABLE[i];
        PwmTiming t = {0, 0, 0};
        CHECK(pwm_compute_timing(F_TIM_HZ, row->frequency_hz, row->duty_permille, &t));
        CHECK_EQ(row->psc, t.psc);
        CHECK_EQ(row->arr, t.arr);
        CHECK_EQ(row->ccr, t.ccr);
        // Lectura inversa, como en pwm_get_status(): registros -> frecuencia y duty.
        CHECK_EQ(row->actual_mhz, pwm_frequency_millihertz(F_TIM_HZ, t.psc, t.arr));
        CHECK_EQ(row->duty_permille, pwm_duty_permille(t.arr, t.ccr));
    }
}

static void test_smallest_prescaler_keeps_arr_in_16_bits(void) {
    PwmTiming t = {0, 0, 0};
    // 32 MHz / 489 Hz = 65440 cuentas: todavia cabe con PSC = 0.
    CHECK(pwm_compute_timing(F_TIM_HZ, 489, 500, &t));
    CHECK_EQ(0, t.psc);
    CHECK_EQ(65439, t.arr);
    // 32 MHz / 488 Hz = 65574 cuentas: ya no cabe, PSC pasa a 1.
    CHECK(pwm_compute_timing(F_TIM_HZ, 488, 500, &t));
    CHECK_EQ(1, t.psc);
    CHECK_EQ(32786, t.arr);
    CHECK_EQ(16394, t.ccr);
}

static void test_duty_boundaries(void) {
    PwmTiming t = {0, 0, 0};
    CHECK(pwm_compute_timing(F_TIM_HZ, 1000, 0, &t));
    CHECK_EQ(0, t.ccr);  // 0 %: siempre en bajo
    CHECK(pwm_compute_timing(F_TIM_HZ, 1000, PWM_DUTY_FULL_SCALE, &t));
    CHECK_EQ(32000, t.ccr);  // 100 %: CCR = ARR + 1, siempre en alto
    CHECK_EQ(1000, pwm_duty_permille(t.arr, t.ccr));
}

static void test_rejects_and_leaves_output_untouched(void) {
    const PwmTiming sentinel = {11, 22, 33};
    PwmTiming t = sentinel;

    CHECK(!pwm_compute_timing(F_TIM_HZ, 0, 500, &t));      // 0 Hz
    CHECK(!pwm_compute_timing(F_TIM_HZ, 1000, 1001, &t));  // duty > 100 %
    CHECK(!pwm_compute_timing(F_TIM_HZ, 1000, 500, NULL));
    CHECK(!pwm_compute_timing(0, 1000, 500, &t));          // sin reloj
    CHECK_EQ(sentinel.psc, t.psc);
    CHECK_EQ(sentinel.arr, t.arr);
    CHECK_EQ(sentinel.ccr, t.ccr);
}

static void test_highest_frequency_the_clock_can_make(void) {
    // Hacen falta al menos 2 cuentas por periodo (ARR >= 1).
    PwmTiming t = {0, 0, 0};
    CHECK(pwm_compute_timing(F_TIM_HZ, 21333333, 500, &t));
    CHECK_EQ(0, t.psc);
    CHECK_EQ(1, t.arr);
    CHECK(!pwm_compute_timing(F_TIM_HZ, 21333334, 500, &t));
}

static void test_frequency_range_of_the_cli(void) {
    CHECK(!pwm_frequency_in_range(0));
    CHECK(pwm_frequency_in_range(PWM_MIN_FREQUENCY_HZ));
    CHECK(pwm_frequency_in_range(1));
    CHECK(pwm_frequency_in_range(100000));
    CHECK(!pwm_frequency_in_range(100001));
    CHECK(!pwm_frequency_in_range(200000));  // caso 8 de la simulacion
    CHECK_EQ(100000, PWM_MAX_FREQUENCY_HZ);
}

static void test_compare_rounds_to_nearest(void) {
    CHECK_EQ(928, pwm_compare_for(31999, 29));  // 2,9 % a 1 kHz
    CHECK_EQ(2, pwm_compare_for(2, 500));       // 3 cuentas * 0,5 = 1,5 -> 2
    CHECK_EQ(0, pwm_compare_for(2, 166));       // 0,498 -> 0
    CHECK_EQ(1, pwm_compare_for(2, 167));       // 0,501 -> 1
    CHECK_EQ(65536, pwm_compare_for(65535, 1000));
}

static void test_duty_read_back_is_clamped(void) {
    CHECK_EQ(0, pwm_duty_permille(31999, 0));
    CHECK_EQ(250, pwm_duty_permille(31999, 8000));
    CHECK_EQ(1000, pwm_duty_permille(31999, 40000));  // CCR > ARR + 1 cuenta como 100 %
}

void suite_pwm_timing(void) {
    RUN_TEST(test_readme_table);
    RUN_TEST(test_smallest_prescaler_keeps_arr_in_16_bits);
    RUN_TEST(test_duty_boundaries);
    RUN_TEST(test_rejects_and_leaves_output_untouched);
    RUN_TEST(test_highest_frequency_the_clock_can_make);
    RUN_TEST(test_frequency_range_of_the_cli);
    RUN_TEST(test_compare_rounds_to_nearest);
    RUN_TEST(test_duty_read_back_is_clamped);
}
