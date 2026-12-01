// =============================================================================
//  cli_parse.h - Palabras y validacion de argumentos de la CLI (C puro)
// -----------------------------------------------------------------------------
//  No imprime nada ni conoce los comandos: cli.cpp decide que mensaje dar.
// =============================================================================
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "brightness.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CLI_MAX_ARGS      4     // palabras por linea, incluido el comando
#define CLI_TOO_MANY_ARGS (-1)  // resultado de cli_tokenize() con mas palabras

// Parte la linea (la modifica) en palabras separadas por espacios o tabuladores.
// Devuelve cuantas hay (0 = linea vacia), o CLI_TOO_MANY_ARGS si pasan de
// CLI_MAX_ARGS. argv[i] apunta dentro de la linea.
int cli_tokenize(char* line, char* argv[CLI_MAX_ARGS]);

// Entero decimal sin signo; rechaza vacio, signos, letras y mas de 9 cifras.
// Si lo rechaza, *value no se toca.
bool cli_parse_uint(const char* text, uint32_t* value);

// "linear" o "gamma".
bool cli_parse_curve(const char* text, BrightnessCurve* curve);

// Exactamente un argumento: "on" u "off" (argv[0] es el comando).
bool cli_parse_on_off(int argc, char* argv[], bool* on);

#ifdef __cplusplus
}
#endif
