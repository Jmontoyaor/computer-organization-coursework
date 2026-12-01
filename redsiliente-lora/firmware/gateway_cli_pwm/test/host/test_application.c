// =============================================================================
//  test_application.c - Modos LEVEL / MANUAL / FADE (README, secciones 6 y 7)
// -----------------------------------------------------------------------------
//  application.c guarda su estado en variables del modulo, como en la placa:
//  cada prueba empieza con application_init(), que vuelve al nivel 0 %.
// =============================================================================
#include <stddef.h>
#include "application.h"
#include "check.h"
#include "stub_pwm.h"

static AppStatus status(void) {
    AppStatus s;
    application_get_status(&s);
    return s;
}

// Debe ser la primera prueba: comprueba el estado con el que arranca la placa.
static void test_starts_in_level_mode_with_gamma(void) {
    application_init();
    const AppStatus s = status();
    CHECK_EQ(APP_MODE_LEVEL, s.mode);
    CHECK_EQ(CURVE_GAMMA, s.curve);
    CHECK_EQ(0, s.brightness_percent);
    CHECK_EQ(0, stub_pwm_duty_permille);
}

static void test_button_cycles_levels_and_wraps(void) {
    static const uint32_t levels[] = {20, 40, 60, 80, 100, 0, 20};
    static const uint32_t gamma[] = {29, 133, 325, 612, 1000, 0, 29};
    application_init();
    application_set_curve(CURVE_GAMMA);
    for (size_t i = 0; i < sizeof levels / sizeof levels[0]; ++i) {
        application_on_button_press();
        CHECK_EQ(APP_MODE_LEVEL, status().mode);
        CHECK_EQ(levels[i], status().brightness_percent);
        CHECK_EQ(gamma[i], stub_pwm_duty_permille);
    }
}

static void test_linear_levels(void) {
    application_init();
    application_set_curve(CURVE_LINEAR);
    for (uint32_t level = 20; level <= 100; level += 20) {
        application_on_button_press();
        CHECK_EQ(level, status().brightness_percent);
        CHECK_EQ(level * 10, stub_pwm_duty_permille);
    }
}

static void test_manual_duty(void) {
    application_init();
    CHECK(application_set_duty_percent(50));
    CHECK_EQ(APP_MODE_MANUAL, status().mode);
    CHECK_EQ(500, stub_pwm_duty_permille);
    CHECK(application_set_duty_percent(100));
    CHECK_EQ(1000, stub_pwm_duty_permille);

    const unsigned calls = stub_pwm_calls;
    CHECK(!application_set_duty_percent(101));  // fuera de rango: no toca el PWM
    CHECK(!application_set_duty_percent(150));
    CHECK_EQ(calls, stub_pwm_calls);
    CHECK_EQ(1000, stub_pwm_duty_permille);

    CHECK(application_set_duty_percent(0));
    CHECK_EQ(0, stub_pwm_duty_permille);
}

static void test_set_brightness_accepts_only_levels(void) {
    application_init();
    application_set_curve(CURVE_GAMMA);
    CHECK(application_set_brightness(40));
    CHECK_EQ(APP_MODE_LEVEL, status().mode);
    CHECK_EQ(40, status().brightness_percent);
    CHECK_EQ(133, stub_pwm_duty_permille);

    const unsigned calls = stub_pwm_calls;
    CHECK(!application_set_brightness(33));
    CHECK(!application_set_brightness(101));
    CHECK_EQ(calls, stub_pwm_calls);
    CHECK_EQ(40, status().brightness_percent);

    application_on_button_press();  // sigue desde el nivel elegido
    CHECK_EQ(60, status().brightness_percent);
}

static void test_press_from_manual_returns_to_level_zero(void) {
    application_init();
    CHECK(application_set_brightness(60));
    CHECK(application_set_duty_percent(50));
    application_on_button_press();
    CHECK_EQ(APP_MODE_LEVEL, status().mode);
    CHECK_EQ(0, status().brightness_percent);
    CHECK_EQ(0, stub_pwm_duty_permille);
    application_on_button_press();
    CHECK_EQ(20, status().brightness_percent);
}

static void test_curve_change_reapplies_except_in_manual(void) {
    application_init();
    application_set_curve(CURVE_GAMMA);
    CHECK(application_set_brightness(20));
    CHECK_EQ(29, stub_pwm_duty_permille);
    application_set_curve(CURVE_LINEAR);
    CHECK_EQ(200, stub_pwm_duty_permille);

    CHECK(application_set_duty_percent(30));
    const unsigned calls = stub_pwm_calls;
    application_set_curve(CURVE_GAMMA);  // en MANUAL el duty no cambia
    CHECK_EQ(calls, stub_pwm_calls);
    CHECK_EQ(300, stub_pwm_duty_permille);
    CHECK_EQ(CURVE_GAMMA, status().curve);
}

static void test_task_does_nothing_outside_fade(void) {
    application_init();
    const unsigned calls = stub_pwm_calls;
    application_task(50000);
    CHECK(application_set_duty_percent(10));
    application_task(60000);
    CHECK_EQ(calls + 1, stub_pwm_calls);  // solo la llamada de set_duty
}

static void test_fade_sweeps_0_100_0_in_4_seconds(void) {
    const uint32_t start_ms = 100000;
    application_init();
    application_start_fade(CURVE_LINEAR);
    CHECK_EQ(APP_MODE_FADE, status().mode);
    CHECK_EQ(CURVE_LINEAR, status().curve);
    CHECK_EQ(0, status().brightness_percent);
    CHECK_EQ(0, stub_pwm_duty_permille);

    application_task(start_ms);  // primer paso
    CHECK_EQ(1, status().brightness_percent);
    application_task(start_ms + 19);  // menos de 20 ms: sin paso
    CHECK_EQ(1, status().brightness_percent);

    uint32_t peak_step = 0;
    for (uint32_t step = 2; step <= 200; ++step) {
        application_task(start_ms + 20 * (step - 1));
        if (status().brightness_percent == 100) peak_step = step;
    }
    CHECK_EQ(100, peak_step);                    // 100 pasos de subida...
    CHECK_EQ(0, status().brightness_percent);    // ...y 100 de bajada
    CHECK_EQ(0, stub_pwm_duty_permille);
    application_task(start_ms + 4000);  // 200 pasos de 20 ms = 4 s: el ciclo se repite
    CHECK_EQ(1, status().brightness_percent);
    CHECK_EQ(10, stub_pwm_duty_permille);
    CHECK_EQ(APP_MODE_FADE, status().mode);
}

static void test_press_or_fade_off_leaves_fade(void) {
    application_init();
    application_start_fade(CURVE_GAMMA);
    application_on_button_press();
    CHECK_EQ(APP_MODE_LEVEL, status().mode);
    CHECK_EQ(0, status().brightness_percent);

    application_start_fade(CURVE_GAMMA);
    CHECK(application_set_brightness(0));  // lo que hace "fade off"
    CHECK_EQ(APP_MODE_LEVEL, status().mode);
    application_on_button_press();
    CHECK_EQ(20, status().brightness_percent);
}

static void test_mode_names(void) {
    CHECK_STR("level (button)", application_mode_name(APP_MODE_LEVEL));
    CHECK_STR("manual duty", application_mode_name(APP_MODE_MANUAL));
    CHECK_STR("fade", application_mode_name(APP_MODE_FADE));
    CHECK_STR("?", application_mode_name((AppMode)99));
}

void suite_application(void) {
    RUN_TEST(test_starts_in_level_mode_with_gamma);
    RUN_TEST(test_button_cycles_levels_and_wraps);
    RUN_TEST(test_linear_levels);
    RUN_TEST(test_manual_duty);
    RUN_TEST(test_set_brightness_accepts_only_levels);
    RUN_TEST(test_press_from_manual_returns_to_level_zero);
    RUN_TEST(test_curve_change_reapplies_except_in_manual);
    RUN_TEST(test_task_does_nothing_outside_fade);
    RUN_TEST(test_fade_sweeps_0_100_0_in_4_seconds);
    RUN_TEST(test_press_or_fade_off_leaves_fade);
    RUN_TEST(test_mode_names);
}
