// =============================================================================
//  test_main.c - Ejecuta todas las pruebas de los modulos en C
// =============================================================================
#include "check.h"

int main(void) {
    suite_pwm_timing();
    suite_brightness();
    suite_button_fsm();
    suite_line_buffer();
    suite_cli_parse();
    suite_clock_decode();
    suite_application();
    return check_report();
}
