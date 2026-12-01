// =============================================================================
//  serial_line.cpp - Lectura de la UART y eco; las lineas se arman en
//  line_buffer.c
// =============================================================================
#include "serial_line.h"
#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>

namespace {

constexpr size_t PRINTF_BUFFER = 160;

LineBuffer g_buffer;

}  // namespace

void serial_init(uint32_t baud) {
    line_buffer_init(&g_buffer);
    Serial.begin(baud);  // STM32duino: Serial = USART2, 8N1
}

SerialLineResult serial_task(const char** line) {
    while (Serial.available() > 0) {
        const char c = static_cast<char>(Serial.read());
        LineEcho echo;
        const LineBufferResult result = line_buffer_feed(&g_buffer, c, &echo);

        // Eco: el monitor no muestra lo que se teclea.
        switch (echo) {
            case LINE_ECHO_CHAR:      Serial.write(c); break;
            case LINE_ECHO_BACKSPACE: Serial.print("\b \b"); break;
            case LINE_ECHO_NEWLINE:   Serial.print("\r\n"); break;
            case LINE_ECHO_NONE:      break;
        }
        if (result == LINE_BUFFER_OVERFLOW) return SERIAL_LINE_OVERFLOW;
        if (result == LINE_BUFFER_READY) {
            *line = line_buffer_text(&g_buffer);
            return SERIAL_LINE_READY;
        }
    }
    return SERIAL_LINE_NONE;
}

void serial_printf(const char* format, ...) {
    char buffer[PRINTF_BUFFER];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    Serial.print(buffer);
}
