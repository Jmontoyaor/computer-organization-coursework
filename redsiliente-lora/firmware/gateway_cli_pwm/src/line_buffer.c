// =============================================================================
//  line_buffer.c - Ensamblado de lineas con borrado y limite de longitud
// =============================================================================
#include "line_buffer.h"

#define ASCII_BACKSPACE 0x08
#define ASCII_DELETE    0x7F

void line_buffer_init(LineBuffer* lb) {
    lb->text[0] = '\0';
    lb->length = 0;
    lb->overflowed = false;
    lb->last_was_cr = false;
}

LineBufferResult line_buffer_feed(LineBuffer* lb, char c, LineEcho* echo) {
    *echo = LINE_ECHO_NONE;

    if (c == '\n' && lb->last_was_cr) {  // el '\n' de un "\r\n" ya se proceso
        lb->last_was_cr = false;
        return LINE_BUFFER_NONE;
    }
    lb->last_was_cr = (c == '\r');

    if (c == '\r' || c == '\n') {
        *echo = LINE_ECHO_NEWLINE;
        const bool overflowed = lb->overflowed;
        lb->text[lb->length] = '\0';
        lb->length = 0;
        lb->overflowed = false;
        return overflowed ? LINE_BUFFER_OVERFLOW : LINE_BUFFER_READY;
    }
    if (c == ASCII_BACKSPACE || c == ASCII_DELETE) {
        if (lb->length > 0) {
            lb->length--;
            *echo = LINE_ECHO_BACKSPACE;
        }
        return LINE_BUFFER_NONE;
    }
    if (c < 0x20 || c > 0x7E) return LINE_BUFFER_NONE;  // ignora control y no ASCII

    if (lb->length >= LINE_BUFFER_MAX) {
        lb->overflowed = true;  // no se escribe fuera del buffer
        return LINE_BUFFER_NONE;
    }
    lb->text[lb->length++] = c;
    *echo = LINE_ECHO_CHAR;  // eco: el monitor no muestra lo que se teclea
    return LINE_BUFFER_NONE;
}

const char* line_buffer_text(const LineBuffer* lb) { return lb->text; }
