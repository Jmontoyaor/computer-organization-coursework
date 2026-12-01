# =============================================================================
#  Pruebas en el PC (host) de los modulos en C que no dependen del hardware
# -----------------------------------------------------------------------------
#    make -C test/host        -> compila y ejecuta todas las pruebas
#
#  Solo se compilan los .c puros de src/ (los .cpp usan el core de Arduino) y
#  un doble de prueba de pwm_set_duty_permille() para application.c.
#  El ejecutable se crea en un directorio temporal que se borra al terminar,
#  asi no quedan archivos generados en el repositorio. Sale con error si la
#  compilacion tiene advertencias o si falla alguna comprobacion.
# =============================================================================
CC       = gcc
CFLAGS   = -std=c11 -Wall -Wextra -Werror -pedantic -O2
CPPFLAGS = -I../../include -I.
LDLIBS   = -lm

MODULES  = pwm_timing brightness button_fsm line_buffer cli_parse clock_decode application
SOURCES  = $(addprefix ../../src/,$(addsuffix .c,$(MODULES)))
TESTS    = $(addprefix test_,$(addsuffix .c,$(MODULES)))
HARNESS  = check.c stub_pwm.c test_main.c

.PHONY: all test
all: test

test:
	@tmp=$$(mktemp -d) && trap 'rm -rf "$$tmp"' EXIT && \
	$(CC) $(CPPFLAGS) $(CFLAGS) -o "$$tmp/run_tests" $(SOURCES) $(TESTS) $(HARNESS) $(LDLIBS) && \
	"$$tmp/run_tests"
