// =============================================================================
//  button_fsm.c - Maquina de estados del boton
// =============================================================================
#include "button_fsm.h"

static void enter(ButtonFsm* fsm, ButtonState next, uint32_t now_ms) {
    fsm->state = next;
    fsm->state_since_ms = now_ms;
}

void button_fsm_init(ButtonFsm* fsm, uint32_t now_ms) {
    fsm->last_active = false;
    fsm->raw_edges = 0;
    fsm->press_events = 0;
    fsm->rejected_bounces = 0;
    enter(fsm, BUTTON_RELEASED, now_ms);
}

bool button_fsm_step(ButtonFsm* fsm, bool active, uint32_t now_ms) {
    if (active != fsm->last_active) {
        fsm->raw_edges++;
        fsm->last_active = active;
    }
    const bool settled = (now_ms - fsm->state_since_ms) >= BUTTON_DEBOUNCE_MS;

    switch (fsm->state) {
        case BUTTON_RELEASED:
            if (active) enter(fsm, BUTTON_DEBOUNCE_PRESS, now_ms);
            break;

        case BUTTON_DEBOUNCE_PRESS:
            if (!active) {
                fsm->rejected_bounces++;
                enter(fsm, BUTTON_RELEASED, now_ms);
            } else if (settled) {
                enter(fsm, BUTTON_PRESSED, now_ms);
                fsm->press_events++;
                return true;  // el evento sale al confirmar la pulsacion
            }
            break;

        case BUTTON_PRESSED:
            if (!active) enter(fsm, BUTTON_DEBOUNCE_RELEASE, now_ms);
            break;

        case BUTTON_DEBOUNCE_RELEASE:
            if (active) {
                fsm->rejected_bounces++;
                enter(fsm, BUTTON_PRESSED, now_ms);
            } else if (settled) {
                enter(fsm, BUTTON_RELEASED, now_ms);
            }
            break;
    }
    return false;
}

const char* button_state_name(ButtonState state) {
    switch (state) {
        case BUTTON_RELEASED:         return "RELEASED";
        case BUTTON_DEBOUNCE_PRESS:   return "DEBOUNCE_PRESS";
        case BUTTON_PRESSED:          return "PRESSED";
        case BUTTON_DEBOUNCE_RELEASE: return "DEBOUNCE_RELEASE";
    }
    return "?";
}
