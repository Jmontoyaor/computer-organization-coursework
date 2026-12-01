// =============================================================================
//  cli_parse.c - Palabras y validacion de argumentos
// =============================================================================
#include "cli_parse.h"
#include <stdlib.h>
#include <string.h>

int cli_tokenize(char* line, char* argv[CLI_MAX_ARGS]) {
    int argc = 0;
    for (char* token = strtok(line, " \t"); token != NULL; token = strtok(NULL, " \t")) {
        if (argc == CLI_MAX_ARGS) return CLI_TOO_MANY_ARGS;
        argv[argc++] = token;
    }
    return argc;
}

bool cli_parse_uint(const char* text, uint32_t* value) {
    if (text == NULL || *text == '\0' || strlen(text) > 9) return false;
    for (const char* p = text; *p; ++p) {
        if (*p < '0' || *p > '9') return false;
    }
    *value = (uint32_t)strtoul(text, NULL, 10);
    return true;
}

bool cli_parse_curve(const char* text, BrightnessCurve* curve) {
    if (text == NULL) return false;
    if (strcmp(text, "linear") == 0) *curve = CURVE_LINEAR;
    else if (strcmp(text, "gamma") == 0) *curve = CURVE_GAMMA;
    else return false;
    return true;
}

bool cli_parse_on_off(int argc, char* argv[], bool* on) {
    if (argc != 2) return false;
    if (strcmp(argv[1], "on") == 0) *on = true;
    else if (strcmp(argv[1], "off") == 0) *on = false;
    else return false;
    return true;
}
