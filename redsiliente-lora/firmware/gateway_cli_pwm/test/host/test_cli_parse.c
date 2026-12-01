// =============================================================================
//  test_cli_parse.c - Palabras y validacion de argumentos (README, seccion 8)
// =============================================================================
#include <stddef.h>
#include <string.h>
#include "check.h"
#include "cli_parse.h"

// ---- cli_parse_uint ---------------------------------------------------------

static void test_uint_accepts_digits_only(void) {
    uint32_t value = 0;
    CHECK(cli_parse_uint("150", &value));
    CHECK_EQ(150, value);  // el rango (0-100 en duty) lo valida cada comando
    CHECK(cli_parse_uint("0", &value));
    CHECK_EQ(0, value);
    CHECK(cli_parse_uint("100000", &value));
    CHECK_EQ(100000, value);
    CHECK(cli_parse_uint("999999999", &value));  // 9 cifras: el maximo
    CHECK_EQ(999999999, value);
    CHECK(cli_parse_uint("000000007", &value));
    CHECK_EQ(7, value);
}

static void test_uint_rejects_and_keeps_value(void) {
    static const char* const rejected[] = {
        "abc", "", "-1", "+1", "1a", " 1", "1 ", "1.5", "0x10",
        "1234567890",  // 10 cifras
        "0000000001",  // 10 caracteres aunque valga 1
    };
    for (size_t i = 0; i < sizeof rejected / sizeof rejected[0]; ++i) {
        uint32_t value = 4242;
        CHECK(!cli_parse_uint(rejected[i], &value));
        CHECK_EQ(4242, value);
    }
    uint32_t value = 4242;
    CHECK(!cli_parse_uint(NULL, &value));
    CHECK_EQ(4242, value);
}

// ---- cli_parse_curve y cli_parse_on_off -------------------------------------

static void test_curve_names(void) {
    BrightnessCurve curve = CURVE_GAMMA;
    CHECK(cli_parse_curve("linear", &curve));
    CHECK_EQ(CURVE_LINEAR, curve);
    CHECK(cli_parse_curve("gamma", &curve));
    CHECK_EQ(CURVE_GAMMA, curve);

    curve = CURVE_LINEAR;
    CHECK(!cli_parse_curve("Gamma", &curve));  // distingue mayusculas
    CHECK(!cli_parse_curve("off", &curve));
    CHECK(!cli_parse_curve("", &curve));
    CHECK(!cli_parse_curve(NULL, &curve));
    CHECK_EQ(CURVE_LINEAR, curve);
}

static void test_on_off(void) {
    char cmd[] = "pwm";
    char on_text[] = "on";
    char off_text[] = "off";
    char bad[] = "ON";
    char* on_args[] = {cmd, on_text};
    char* off_args[] = {cmd, off_text};
    char* bad_args[] = {cmd, bad};
    char* three_args[] = {cmd, on_text, off_text};

    bool on = false;
    CHECK(cli_parse_on_off(2, on_args, &on));
    CHECK(on);
    CHECK(cli_parse_on_off(2, off_args, &on));
    CHECK(!on);

    on = true;
    CHECK(!cli_parse_on_off(2, bad_args, &on));
    CHECK(!cli_parse_on_off(1, on_args, &on));     // falta el argumento
    CHECK(!cli_parse_on_off(3, three_args, &on));  // sobra uno
    CHECK(on);
}

// ---- cli_tokenize -----------------------------------------------------------

static void test_tokenize_splits_on_spaces_and_tabs(void) {
    char line[] = "  set   duty\t50  ";
    char* argv[CLI_MAX_ARGS];
    CHECK_EQ(3, cli_tokenize(line, argv));
    CHECK_STR("set", argv[0]);
    CHECK_STR("duty", argv[1]);
    CHECK_STR("50", argv[2]);
    CHECK(argv[0] >= line && argv[0] < line + sizeof line);  // apunta dentro de la linea
}

static void test_tokenize_empty_line(void) {
    char empty[] = "";
    char blanks[] = "   \t ";
    char* argv[CLI_MAX_ARGS];
    CHECK_EQ(0, cli_tokenize(empty, argv));
    CHECK_EQ(0, cli_tokenize(blanks, argv));
}

static void test_tokenize_limit_of_four_words(void) {
    char four[] = "a b c d";
    char five[] = "set duty 50 now please";
    char* argv[CLI_MAX_ARGS];
    CHECK_EQ(4, CLI_MAX_ARGS);
    CHECK_EQ(4, cli_tokenize(four, argv));
    CHECK_STR("d", argv[3]);
    CHECK_EQ(CLI_TOO_MANY_ARGS, cli_tokenize(five, argv));  // "ERROR: too many arguments"
}

void suite_cli_parse(void) {
    RUN_TEST(test_uint_accepts_digits_only);
    RUN_TEST(test_uint_rejects_and_keeps_value);
    RUN_TEST(test_curve_names);
    RUN_TEST(test_on_off);
    RUN_TEST(test_tokenize_splits_on_spaces_and_tabs);
    RUN_TEST(test_tokenize_empty_line);
    RUN_TEST(test_tokenize_limit_of_four_words);
}
