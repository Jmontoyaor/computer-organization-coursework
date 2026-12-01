// =============================================================================
//  button_fsm.h - Maquina de estados del antirrebote (C puro, sin hardware)
// -----------------------------------------------------------------------------
//  RELEASED --nivel activo--> DEBOUNCE_PRESS --estable 20 ms--> PRESSED (evento)
//  PRESSED --nivel inactivo--> DEBOUNCE_RELEASE --estable 20 ms--> RELEASED
//  Si el nivel vuelve atras durante el antirrebote, se regresa al estado previo
//  sin generar evento: eso es un rebote.
//  Recibe el nivel ya interpretado (activo = pulsado) y el tiempo en ms; quien
//  lee el pin (button.cpp) decide que nivel significa "pulsado".
// =============================================================================
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BUTTON_RELEASED,
    BUTTON_DEBOUNCE_PRESS,
    BUTTON_PRESSED,
    BUTTON_DEBOUNCE_RELEASE,
} ButtonState;

#define BUTTON_DEBOUNCE_MS UINT32_C(20)

typedef struct {
    ButtonState state;
    bool     last_active;       // ultimo nivel muestreado (true = pulsado)
    uint32_t state_since_ms;    // cuando se entro al estado actual
    uint32_t raw_edges;         // cambios de nivel vistos (incluye rebotes)
    uint32_t press_events;      // pulsaciones validas
    uint32_t rejected_bounces;  // cambios descartados por el antirrebote
} ButtonFsm;

// Estado inicial: RELEASED con el boton en reposo y los contadores en 0.
void button_fsm_init(ButtonFsm* fsm, uint32_t now_ms);

// Una muestra del pin. Devuelve true UNA vez por pulsacion valida.
// now_ms puede dar la vuelta (millis()): se compara con resta sin signo.
bool button_fsm_step(ButtonFsm* fsm, bool active, uint32_t now_ms);

const char* button_state_name(ButtonState state);

#ifdef __cplusplus
}
#endif
