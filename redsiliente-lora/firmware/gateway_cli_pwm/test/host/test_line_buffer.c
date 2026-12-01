// =============================================================================
//  test_line_buffer.c - Ensamblado de lineas (README, seccion 8)
// =============================================================================
#include <stddef.h>
#include <string.h>
#include "check.h"
#include "line_buffer.h"

// Resultado de pasar una secuencia de bytes, como lo veria serial_task().
typedef struct {
    unsigned ready;                     // lineas completas
    unsigned overflow;                  // lineas descartadas por largas
    char     last[LINE_BUFFER_MAX + 1]; // ultima linea completa
    char     echo[256];                 // lo que se devuelve a la terminal
} Feed;

static void feed_bytes(LineBuffer* lb, const char* bytes, size_t count, Feed* out) {
    memset(out, 0, sizeof(*out));
    size_t echo_len = 0;
    for (size_t i = 0; i < count; ++i) {
        LineEcho echo = LINE_ECHO_NONE;
        const LineBufferResult result = line_buffer_feed(lb, bytes[i], &echo);
        const char* text = "";
        char one[2] = {bytes[i], '\0'};
        switch (echo) {
            case LINE_ECHO_CHAR:      text = one; break;
            case LINE_ECHO_BACKSPACE: text = "\b \b"; break;
            case LINE_ECHO_NEWLINE:   text = "\r\n"; break;
            case LINE_ECHO_NONE:      break;
        }
        const size_t len = strlen(text);
        if (echo_len + len < sizeof(out->echo)) {
            memcpy(out->echo + echo_len, text, len + 1);
            echo_len += len;
        }
        if (result == LINE_BUFFER_READY) {
            out->ready++;
            strcpy(out->last, line_buffer_text(lb));
        } else if (result == LINE_BUFFER_OVERFLOW) {
            out->overflow++;
        }
    }
}

static void feed(LineBuffer* lb, const char* text, Feed* out) {
    feed_bytes(lb, text, strlen(text), out);
}

// ---- terminadores -----------------------------------------------------------

static void test_cr_ends_a_line(void) {
    LineBuffer lb;
    Feed f;
    line_buffer_init(&lb);
    feed(&lb, "help\r", &f);
    CHECK_EQ(1, f.ready);
    CHECK_STR("help", f.last);
    CHECK_STR("help\r\n", f.echo);
}

static void test_lf_ends_a_line(void) {
    LineBuffer lb;
    Feed f;
    line_buffer_init(&lb);
    feed(&lb, "help\n", &f);
    CHECK_EQ(1, f.ready);
    CHECK_STR("help", f.last);
    CHECK_STR("help\r\n", f.echo);
}

static void test_crlf_is_one_terminator(void) {
    LineBuffer lb;
    Feed f;
    line_buffer_init(&lb);
    feed(&lb, "status\r\n", &f);
    CHECK_EQ(1, f.ready);
    CHECK_STR("status", f.last);
    CHECK_STR("status\r\n", f.echo);  // un solo salto de linea de eco

    feed(&lb, "duty\r\n", &f);  // la siguiente linea empieza limpia
    CHECK_EQ(1, f.ready);
    CHECK_STR("duty", f.last);
}

static void test_other_terminator_pairs_are_two_lines(void) {
    LineBuffer lb;
    Feed f;
    line_buffer_init(&lb);
    feed(&lb, "\r\r", &f);
    CHECK_EQ(2, f.ready);
    CHECK_STR("", f.last);
    feed(&lb, "a\n\rb\r", &f);  // LF + CR no es un par
    CHECK_EQ(3, f.ready);
    CHECK_STR("b", f.last);
    feed(&lb, "\r", &f);
    feed(&lb, "x\n", &f);  // tras CR llega otro caracter: el LF siguiente si cuenta
    CHECK_EQ(1, f.ready);
    CHECK_STR("x", f.last);
}

// ---- edicion y filtro -------------------------------------------------------

static void test_backspace_and_delete(void) {
    LineBuffer lb;
    Feed f;
    line_buffer_init(&lb);
    feed(&lb, "helpx\b\r", &f);
    CHECK_STR("help", f.last);
    CHECK_STR("helpx\b \b\r\n", f.echo);

    feed(&lb, "ab\x7F\x7F" "c\r", &f);  // DEL tambien borra
    CHECK_STR("c", f.last);

    feed(&lb, "\b\bok\r", &f);  // sin nada que borrar no hay eco
    CHECK_STR("ok", f.last);
    CHECK_STR("ok\r\n", f.echo);
}

static void test_only_printable_ascii_is_accepted(void) {
    static const char bytes[] = {'a', 0x01, '\t', 0x1B, 0x1F, (char)0x80, (char)0xFF,
                                 ' ', '~', 'b', '\r'};
    LineBuffer lb;
    Feed f;
    line_buffer_init(&lb);
    feed_bytes(&lb, bytes, sizeof bytes, &f);
    CHECK_EQ(1, f.ready);
    CHECK_STR("a ~b", f.last);  // 0x20 y 0x7E son los limites aceptados
    CHECK_STR("a ~b\r\n", f.echo);
}

// ---- limite de 64 caracteres ------------------------------------------------

static void test_exactly_64_characters_fit(void) {
    char line[LINE_BUFFER_MAX + 2];
    memset(line, 'x', LINE_BUFFER_MAX);
    line[LINE_BUFFER_MAX] = '\r';
    line[LINE_BUFFER_MAX + 1] = '\0';
    LineBuffer lb;
    Feed f;
    line_buffer_init(&lb);
    feed(&lb, line, &f);
    CHECK_EQ(64, LINE_BUFFER_MAX);
    CHECK_EQ(1, f.ready);
    CHECK_EQ(0, f.overflow);
    CHECK_EQ(64, strlen(f.last));
}

static void test_65_characters_overflow_then_recover(void) {
    char line[LINE_BUFFER_MAX + 3];
    memset(line, 'y', LINE_BUFFER_MAX + 1);
    line[LINE_BUFFER_MAX + 1] = '\r';
    line[LINE_BUFFER_MAX + 2] = '\0';
    LineBuffer lb;
    Feed f;
    line_buffer_init(&lb);
    feed(&lb, line, &f);
    CHECK_EQ(0, f.ready);
    CHECK_EQ(1, f.overflow);  // la linea se descarta entera
    CHECK_EQ(LINE_BUFFER_MAX + 2, strlen(f.echo));  // 64 ecos + "\r\n": el 65 no se repite

    feed(&lb, "status\r\n", &f);  // la siguiente linea funciona
    CHECK_EQ(1, f.ready);
    CHECK_EQ(0, f.overflow);
    CHECK_STR("status", f.last);
}

void suite_line_buffer(void) {
    RUN_TEST(test_cr_ends_a_line);
    RUN_TEST(test_lf_ends_a_line);
    RUN_TEST(test_crlf_is_one_terminator);
    RUN_TEST(test_other_terminator_pairs_are_two_lines);
    RUN_TEST(test_backspace_and_delete);
    RUN_TEST(test_only_printable_ascii_is_accepted);
    RUN_TEST(test_exactly_64_characters_fit);
    RUN_TEST(test_65_characters_overflow_then_recover);
}
