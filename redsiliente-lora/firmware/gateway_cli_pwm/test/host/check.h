// =============================================================================
//  check.h - Afirmaciones minimas para las pruebas en el PC (sin dependencias)
// -----------------------------------------------------------------------------
//  CHECK(cond), CHECK_EQ(esperado, obtenido) y CHECK_STR(esperado, obtenido)
//  cuentan cada comprobacion. Un fallo se informa con archivo y linea y la
//  prueba sigue con la siguiente comprobacion. test_main.c imprime el total y
//  sale con 1 si hubo algun fallo.
// =============================================================================
#pragma once
#include <stdbool.h>
#include <stdint.h>

void check_true(bool ok, const char* expr, const char* file, int line);
void check_eq(uint64_t expected, uint64_t actual, const char* expr, const char* file, int line);
void check_str(const char* expected, const char* actual, const char* expr, const char* file,
               int line);
void run_test(void (*test)(void), const char* file, const char* name);
int  check_report(void);  // imprime el total; devuelve 0 si no hubo fallos

#define CHECK(cond) check_true((cond), #cond, __FILE__, __LINE__)
#define CHECK_EQ(expected, actual) \
    check_eq((uint64_t)(expected), (uint64_t)(actual), #actual, __FILE__, __LINE__)
#define CHECK_STR(expected, actual) check_str((expected), (actual), #actual, __FILE__, __LINE__)
#define RUN_TEST(test) run_test(test, __FILE__, #test)  // imprime PASS/FAIL modulo/prueba

// Una funcion por archivo de pruebas (un archivo por modulo).
void suite_pwm_timing(void);
void suite_brightness(void);
void suite_button_fsm(void);
void suite_line_buffer(void);
void suite_cli_parse(void);
void suite_clock_decode(void);
void suite_application(void);
