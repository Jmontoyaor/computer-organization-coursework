// =============================================================================
//  button.cpp - Lectura del pin del boton; la maquina de estados esta en
//  button_fsm.c
// =============================================================================
#include "button.h"
#include <Arduino.h>

namespace {

uint32_t  g_pin = 0;
bool      g_active_high = true;
ButtonFsm g_fsm = {BUTTON_RELEASED, false, 0, 0, 0, 0};

}  // namespace

void button_init(uint32_t pin, bool internal_pullup) {
    g_pin = pin;
    pinMode(pin, internal_pullup ? INPUT_PULLUP : INPUT);
    delayMicroseconds(50);  // que la entrada se asiente tras activar el pull-up
    const bool idle_level = digitalRead(pin) == HIGH;
    g_active_high = !idle_level;
    button_fsm_init(&g_fsm, millis());  // el nivel de reposo cuenta como inactivo
}

bool button_task(uint32_t now_ms) {
    const bool raw = digitalRead(g_pin) == HIGH;
    return button_fsm_step(&g_fsm, raw == g_active_high, now_ms);
}

void button_get_status(ButtonStatus* out) {
    if (out == nullptr) return;
    out->state = g_fsm.state;
    out->active_high = g_active_high;
    // Ultima lectura del pin: el nivel activo si estaba pulsado, el otro si no.
    out->raw_level = g_fsm.last_active ? g_active_high : !g_active_high;
    out->raw_edges = g_fsm.raw_edges;
    out->press_events = g_fsm.press_events;
    out->rejected_bounces = g_fsm.rejected_bounces;
}
