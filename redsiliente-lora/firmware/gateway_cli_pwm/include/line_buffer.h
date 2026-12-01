// =============================================================================
//  line_buffer.h - Ensamblado de lineas byte a byte (C puro, sin hardware)
// -----------------------------------------------------------------------------
//  Una linea termina en '\r', '\n' o "\r\n" (el par cuenta como un solo fin).
//  Retroceso (0x08) y DEL (0x7F) borran el ultimo caracter; se ignoran los
//  caracteres de control y los que no son ASCII imprimible. Si la linea pasa de
//  LINE_BUFFER_MAX caracteres se descarta entera al llegar el terminador.
//  No lee la UART ni escribe en ella: dice que eco corresponde y serial_line.cpp
//  lo envia.
// =============================================================================
#pragma once
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LINE_BUFFER_MAX 64  // caracteres utiles por linea

typedef enum {
    LINE_BUFFER_NONE,      // aun no hay linea completa
    LINE_BUFFER_READY,     // hay una linea en el buffer
    LINE_BUFFER_OVERFLOW,  // la linea supero LINE_BUFFER_MAX y se descarto
} LineBufferResult;

// Eco que debe enviarse a la terminal por el byte recibido.
typedef enum {
    LINE_ECHO_NONE,
    LINE_ECHO_CHAR,       // el mismo caracter
    LINE_ECHO_BACKSPACE,  // "\b \b": borra el ultimo caracter en pantalla
    LINE_ECHO_NEWLINE,    // "\r\n"
} LineEcho;

typedef struct {
    char   text[LINE_BUFFER_MAX + 1];
    size_t length;
    bool   overflowed;   // se descarta hasta el siguiente terminador
    bool   last_was_cr;  // para tratar "\r\n" como un solo terminador
} LineBuffer;

void line_buffer_init(LineBuffer* lb);

// Procesa un byte. Con LINE_BUFFER_READY, line_buffer_text() devuelve la linea
// (terminada en '\0'), valida hasta el siguiente byte. *echo nunca queda sin
// valor.
LineBufferResult line_buffer_feed(LineBuffer* lb, char c, LineEcho* echo);
const char* line_buffer_text(const LineBuffer* lb);

#ifdef __cplusplus
}
#endif
