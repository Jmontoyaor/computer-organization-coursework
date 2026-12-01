// =============================================================================
//  test_button_fsm.c - Maquina de estados del boton (README, seccion 7)
// =============================================================================
#include <stddef.h>
#include "button_fsm.h"
#include "check.h"

// ---- tabla de transiciones --------------------------------------------------

static void test_released_goes_to_debounce_press(void) {
    ButtonFsm fsm;
    button_fsm_init(&fsm, 1000);
    CHECK_EQ(BUTTON_RELEASED, fsm.state);
    CHECK(!button_fsm_step(&fsm, false, 1005));  // reposo: no cambia nada
    CHECK_EQ(BUTTON_RELEASED, fsm.state);
    CHECK_EQ(0, fsm.raw_edges);

    CHECK(!button_fsm_step(&fsm, true, 1010));
    CHECK_EQ(BUTTON_DEBOUNCE_PRESS, fsm.state);
    CHECK_EQ(1010, fsm.state_since_ms);  // guarda t0
    CHECK_EQ(1, fsm.raw_edges);
    CHECK_EQ(0, fsm.press_events);
}

static void test_short_press_is_a_bounce(void) {
    ButtonFsm fsm;
    button_fsm_init(&fsm, 1000);
    button_fsm_step(&fsm, true, 1010);
    CHECK(!button_fsm_step(&fsm, true, 1029));  // 19 ms: todavia no
    CHECK_EQ(BUTTON_DEBOUNCE_PRESS, fsm.state);
    CHECK(!button_fsm_step(&fsm, false, 1029));  // vuelve antes de 20 ms
    CHECK_EQ(BUTTON_RELEASED, fsm.state);
    CHECK_EQ(1, fsm.rejected_bounces);
    CHECK_EQ(0, fsm.press_events);
    CHECK_EQ(2, fsm.raw_edges);
}

static void test_stable_press_gives_exactly_one_event(void) {
    ButtonFsm fsm;
    button_fsm_init(&fsm, 1000);
    button_fsm_step(&fsm, true, 1010);
    CHECK(!button_fsm_step(&fsm, true, 1029));
    CHECK(button_fsm_step(&fsm, true, 1030));  // 20 ms estable: evento
    CHECK_EQ(BUTTON_PRESSED, fsm.state);
    CHECK_EQ(1, fsm.press_events);
    CHECK_EQ(0, fsm.rejected_bounces);

    // Mantenerlo pulsado un minuto no genera mas eventos.
    unsigned extra_events = 0;
    for (uint32_t now = 1031; now <= 61030; ++now) {
        if (button_fsm_step(&fsm, true, now)) extra_events++;
    }
    CHECK_EQ(0, extra_events);
    CHECK_EQ(BUTTON_PRESSED, fsm.state);
    CHECK_EQ(1, fsm.press_events);
    CHECK_EQ(1, fsm.raw_edges);
}

static void test_pressed_goes_to_debounce_release(void) {
    ButtonFsm fsm;
    button_fsm_init(&fsm, 1000);
    button_fsm_step(&fsm, true, 1010);
    button_fsm_step(&fsm, true, 1030);
    CHECK(!button_fsm_step(&fsm, false, 1100));
    CHECK_EQ(BUTTON_DEBOUNCE_RELEASE, fsm.state);
    CHECK_EQ(1100, fsm.state_since_ms);  // guarda t0
}

static void test_release_bounce_returns_to_pressed(void) {
    ButtonFsm fsm;
    button_fsm_init(&fsm, 1000);
    button_fsm_step(&fsm, true, 1010);
    button_fsm_step(&fsm, true, 1030);
    button_fsm_step(&fsm, false, 1100);
    CHECK(!button_fsm_step(&fsm, true, 1119));  // vuelve a activo antes de 20 ms
    CHECK_EQ(BUTTON_PRESSED, fsm.state);
    CHECK_EQ(1, fsm.rejected_bounces);
    CHECK_EQ(1, fsm.press_events);  // un rebote al soltar no es otra pulsacion
}

static void test_stable_release_goes_back_to_released(void) {
    ButtonFsm fsm;
    button_fsm_init(&fsm, 1000);
    button_fsm_step(&fsm, true, 1010);
    button_fsm_step(&fsm, true, 1030);
    button_fsm_step(&fsm, false, 1100);
    CHECK(!button_fsm_step(&fsm, false, 1119));
    CHECK_EQ(BUTTON_DEBOUNCE_RELEASE, fsm.state);
    CHECK(!button_fsm_step(&fsm, false, 1120));  // 20 ms inactivo: sin evento
    CHECK_EQ(BUTTON_RELEASED, fsm.state);
    CHECK_EQ(1, fsm.press_events);
    CHECK_EQ(0, fsm.rejected_bounces);
    CHECK_EQ(2, fsm.raw_edges);
}

static void test_debounce_survives_millis_wraparound(void) {
    ButtonFsm fsm;
    button_fsm_init(&fsm, UINT32_C(0xFFFFFFF0));
    button_fsm_step(&fsm, true, UINT32_C(0xFFFFFFF0));
    CHECK(!button_fsm_step(&fsm, true, 3));  // 19 ms despues de t0
    CHECK(button_fsm_step(&fsm, true, 4));   // 20 ms
    CHECK_EQ(1, fsm.press_events);
}

// ---- secuencia de la simulacion (sim/simulacion.resc, caso 9) ----------------

typedef struct {
    uint32_t at_us;  // desde este instante...
    bool active;     // ...el pin tiene este nivel
} Segment;

// Pulsacion con rebotes de 1-3 ms al pulsar y al soltar, igual que en Renode.
static const Segment SIM_PRESS[] = {
    {0, true},       {2000, false},   {3000, true},   {6000, false},
    {7000, true},    {157000, false}, {159000, true}, {160000, false},
};

static void test_simulated_press_with_bounces(void) {
    const uint32_t start_ms = 200;    // B1 en reposo desde el arranque
    const uint32_t end_us = 270000;   // 100 ms + 10 ms tras el ultimo flanco
    ButtonFsm fsm;
    button_fsm_init(&fsm, 0);
    for (uint32_t now = 0; now < start_ms; ++now) button_fsm_step(&fsm, false, now);

    // loop() muestrea muchas veces por milisegundo: aqui cada 100 us.
    unsigned events = 0;
    uint32_t event_ms = 0;
    size_t segment = 0;
    for (uint32_t t_us = 0; t_us < end_us; t_us += 100) {
        while (segment + 1 < sizeof SIM_PRESS / sizeof SIM_PRESS[0] &&
               t_us >= SIM_PRESS[segment + 1].at_us) {
            segment++;
        }
        const uint32_t now = start_ms + t_us / 1000;
        if (button_fsm_step(&fsm, SIM_PRESS[segment].active, now)) {
            events++;
            event_ms = now;
        }
    }
    // sim/resultados/uart.txt: "Raw edges: 8, valid presses: 1, bounces rejected: 3"
    CHECK_EQ(8, fsm.raw_edges);
    CHECK_EQ(1, fsm.press_events);
    CHECK_EQ(3, fsm.rejected_bounces);
    CHECK_EQ(1, events);
    CHECK_EQ(start_ms + 7 + BUTTON_DEBOUNCE_MS, event_ms);  // 20 ms tras el ultimo rebote
    CHECK_EQ(BUTTON_RELEASED, fsm.state);
    CHECK(!fsm.last_active);
}

static void test_state_names(void) {
    CHECK_STR("RELEASED", button_state_name(BUTTON_RELEASED));
    CHECK_STR("DEBOUNCE_PRESS", button_state_name(BUTTON_DEBOUNCE_PRESS));
    CHECK_STR("PRESSED", button_state_name(BUTTON_PRESSED));
    CHECK_STR("DEBOUNCE_RELEASE", button_state_name(BUTTON_DEBOUNCE_RELEASE));
    CHECK_STR("?", button_state_name((ButtonState)99));
    CHECK_EQ(20, BUTTON_DEBOUNCE_MS);
}

void suite_button_fsm(void) {
    RUN_TEST(test_released_goes_to_debounce_press);
    RUN_TEST(test_short_press_is_a_bounce);
    RUN_TEST(test_stable_press_gives_exactly_one_event);
    RUN_TEST(test_pressed_goes_to_debounce_release);
    RUN_TEST(test_release_bounce_returns_to_pressed);
    RUN_TEST(test_stable_release_goes_back_to_released);
    RUN_TEST(test_debounce_survives_millis_wraparound);
    RUN_TEST(test_simulated_press_with_bounces);
    RUN_TEST(test_state_names);
}
