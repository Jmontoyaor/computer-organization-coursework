// =============================================================================
//  brightness.h - Conversion de brillo deseado (%) a duty (por mil)
// -----------------------------------------------------------------------------
//  El ojo responde aprox. de forma logaritmica: un duty lineal concentra el
//  cambio visible en los niveles bajos. La curva gamma D = (B/100)^2.2 reparte
//  mejor los pasos. Es una aproximacion: la respuesta real depende tambien del
//  LED y de su circuito. Modulo en C puro (sin hardware).
// =============================================================================
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CURVE_LINEAR,
    CURVE_GAMMA,
} BrightnessCurve;

#define BRIGHTNESS_GAMMA 2.2f

// Niveles que recorre el boton.
#define BRIGHTNESS_LEVEL_COUNT 6
extern const uint8_t BRIGHTNESS_LEVELS[BRIGHTNESS_LEVEL_COUNT];  // 0, 20, 40, 60, 80, 100

// brightness_percent fuera de 0..100 se recorta.
uint32_t brightness_to_duty_permille(uint32_t brightness_percent, BrightnessCurve curve);
const char* brightness_curve_name(BrightnessCurve curve);
bool brightness_is_level(uint32_t brightness_percent);

#ifdef __cplusplus
}
#endif
