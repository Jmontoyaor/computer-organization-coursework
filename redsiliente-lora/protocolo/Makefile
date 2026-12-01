# =============================================================================
#  Makefile - Libreria C del protocolo Redsiliente y sus pruebas en el PC
# -----------------------------------------------------------------------------
#  make            compila la libreria, las pruebas y protocolo_cli en build/
#  make test       compila y ejecuta todas las pruebas; imprime el total y
#                  termina con error si alguna falla. Si hay python3, tambien
#                  corre el cruce con Python (tests/cruce_python.py).
#  make clean      borra build/
# =============================================================================
CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -Werror -pedantic -O2 -Iinclude
LDLIBS  = -lm
BUILD   = build

FUENTES = src/sha256.c src/hmac_sha256.c src/trama.c src/uart_linea.c
OBJETOS = $(FUENTES:src/%.c=$(BUILD)/%.o)
CABECERAS = $(wildcard include/*.h)
PRUEBAS = test_sha256 test_hmac test_trama test_uart_pty
BINARIOS = $(PRUEBAS:%=$(BUILD)/%) $(BUILD)/protocolo_cli

.PHONY: all test clean

all: $(BUILD)/libprotocolo.a $(BINARIOS)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.c $(CABECERAS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/libprotocolo.a: $(OBJETOS)
	ar rcs $@ $^

$(BUILD)/%: tests/%.c tests/prueba.h $(BUILD)/libprotocolo.a
	$(CC) $(CFLAGS) $< $(BUILD)/libprotocolo.a $(LDLIBS) -o $@

test: all
	@: > $(BUILD)/resumen.txt; fallo=0; \
	for t in $(PRUEBAS); do \
	  ./$(BUILD)/$$t > $(BUILD)/$$t.log 2>&1 || fallo=1; \
	  grep -av '^RESUMEN' $(BUILD)/$$t.log; \
	  grep -a '^RESUMEN' $(BUILD)/$$t.log >> $(BUILD)/resumen.txt || { echo "RESUMEN $$t 0 1" >> $(BUILD)/resumen.txt; fallo=1; }; \
	done; \
	if command -v python3 > /dev/null 2>&1; then \
	  python3 tests/cruce_python.py ./$(BUILD)/protocolo_cli > $(BUILD)/cruce_python.log 2>&1 || fallo=1; \
	  grep -av '^RESUMEN' $(BUILD)/cruce_python.log; \
	  grep -a '^RESUMEN' $(BUILD)/cruce_python.log >> $(BUILD)/resumen.txt || { echo "RESUMEN cruce_python 0 1" >> $(BUILD)/resumen.txt; fallo=1; }; \
	else \
	  echo "python3 no esta instalado: se omite el cruce con Python"; \
	fi; \
	awk '{ok += $$3; mal += $$4} END {printf "TOTAL: %d verificaciones, %d pasaron, %d fallaron\n", ok + mal, ok, mal}' $(BUILD)/resumen.txt; \
	if [ $$fallo -ne 0 ]; then echo "RESULTADO: FALLA"; else echo "RESULTADO: OK"; fi; \
	exit $$fallo

clean:
	rm -rf $(BUILD)
