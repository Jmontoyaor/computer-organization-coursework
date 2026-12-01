// =============================================================================
//  check.c - Contadores y mensajes de check.h
// =============================================================================
#include "check.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static unsigned g_tests = 0;
static unsigned g_checks = 0;
static unsigned g_failures = 0;
static unsigned g_test_failures = 0;  // fallos de la prueba en curso

static void fail_header(const char* file, int line) {
    g_failures++;
    g_test_failures++;
    printf("    %s:%d: ", file, line);
}

void check_true(bool ok, const char* expr, const char* file, int line) {
    g_checks++;
    if (ok) return;
    fail_header(file, line);
    printf("CHECK(%s) failed\n", expr);
}

void check_eq(uint64_t expected, uint64_t actual, const char* expr, const char* file, int line) {
    g_checks++;
    if (expected == actual) return;
    fail_header(file, line);
    printf("%s: expected %" PRIu64 ", got %" PRIu64 "\n", expr, expected, actual);
}

void check_str(const char* expected, const char* actual, const char* expr, const char* file,
               int line) {
    g_checks++;
    if (expected != NULL && actual != NULL && strcmp(expected, actual) == 0) return;
    fail_header(file, line);
    printf("%s: expected \"%s\", got \"%s\"\n", expr, expected ? expected : "(null)",
           actual ? actual : "(null)");
}

// "dir/test_pwm_timing.c" -> "pwm_timing": identifica la prueba con su modulo.
static void print_module(const char* file) {
    const char* base = strrchr(file, '/');
    base = base ? base + 1 : file;
    if (strncmp(base, "test_", 5) == 0) base += 5;
    const char* dot = strrchr(base, '.');
    const int length = dot ? (int)(dot - base) : (int)strlen(base);
    printf("%.*s", length, base);
}

void run_test(void (*test)(void), const char* file, const char* name) {
    g_tests++;
    g_test_failures = 0;
    test();
    printf("%s ", g_test_failures == 0 ? "PASS" : "FAIL");
    print_module(file);
    printf("/%s\n", name);
}

int check_report(void) {
    printf("%u tests, %u checks, %u failures\n", g_tests, g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
