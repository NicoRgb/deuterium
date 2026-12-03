#pragma once

#include "array.h"

#include <stdio.h>

typedef enum
{
    COMPILER_MODE_COMPILE,
    COMPILER_MODE_OBJECT,
    COMPILER_MODE_ASSEMBLY,
    COMPILER_MODE_HLIR,
    COMPILER_MODE_HELP,
    COMPILER_MODE_VERSION
} compiler_mode_t;

typedef enum
{
    COMPILER_VERBOSITY_QUIET,
    COMPILER_VERBOSITY_NORMAL,
    COMPILER_VERBOSITY_VERBOSE,
    COMPILER_VERBOSITY_DEBUG
} compiler_verbosity_t;

typedef struct
{
    compiler_mode_t mode;
    compiler_verbosity_t verbosity;

    const char *outfile;
    const char *cc;
    int output_specified;
    array_t(char *) infiles;
} compiler_config_t;

compiler_config_t *get_global_config(void);

// Returns 1 on success and 0 after printing a command-line error.
int parse_arguments(int argc, char *argv[], compiler_config_t *out_config);
void free_argument_config(compiler_config_t *config);
void print_usage(FILE *stream, const char *program_name);
