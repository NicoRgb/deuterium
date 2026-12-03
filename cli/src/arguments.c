#include "deuterium/cli/arguments.h"

#include <string.h>

#ifndef DEUTERIUM_VERSION
#define DEUTERIUM_VERSION "0.1.0"
#endif

static const char *program_name(int argc, char *argv[])
{
    if (argc > 0 && argv && argv[0] && argv[0][0] != '\0')
        return argv[0];
    return "deuterium";
}

void print_usage(FILE *stream, const char *name)
{
    fprintf(stream,
            "Usage: %s [options] <input.c|input.hlir>...\n"
            "Compile C source or serialized HLIR and link an executable with the GNU toolchain.\n\n"
            "Options:\n"
            "  -h, --help               Show this help and exit\n"
            "  -V, --version            Show version information and exit\n"
            "  -o, --output FILE        Write executable or assembly to FILE (default: a.out)\n"
            "  -c                       Assemble to an object file without linking (default: a.o)\n"
            "  -S, -a, --emit-assembly  Emit assembly instead of invoking the linker\n"
            "      --emit-hlir         Write serialized HLIR instead of assembly or an executable\n"
            "      --cc PROGRAM         GNU-compatible compiler driver (default: cc)\n"
            "  -q, --quiet              Show errors only\n"
            "  -v, --verbose            Show compilation progress\n"
            "      --debug              Show syntax trees, symbol tables, and IR\n"
            "      --log-level LEVEL    Set level to quiet, normal, verbose, or debug\n"
            "      --                   Treat remaining arguments as source files\n",
            name);
}

static int set_verbosity(compiler_config_t *config, const char *value)
{
    if (strcmp(value, "quiet") == 0)
        config->verbosity = COMPILER_VERBOSITY_QUIET;
    else if (strcmp(value, "normal") == 0)
        config->verbosity = COMPILER_VERBOSITY_NORMAL;
    else if (strcmp(value, "verbose") == 0)
        config->verbosity = COMPILER_VERBOSITY_VERBOSE;
    else if (strcmp(value, "debug") == 0)
        config->verbosity = COMPILER_VERBOSITY_DEBUG;
    else
        return 0;
    return 1;
}

static int set_output(compiler_config_t *config, const char *value, const char *name)
{
    if (!value || value[0] == '\0')
    {
        fprintf(stderr, "%s: option '--output' requires a file name\n", name);
        return 0;
    }

    config->outfile = value;
    config->output_specified = 1;
    return 1;
}

static int set_log_level(compiler_config_t *config, const char *value, const char *name)
{
    if (!value || !set_verbosity(config, value))
    {
        fprintf(stderr, "%s: invalid log level '%s' (expected quiet, normal, verbose, or debug)\n", name,
                value ? value : "");
        return 0;
    }
    return 1;
}

static int add_input(compiler_config_t *config, char *path)
{
    array_push(config->infiles, path);
    return 1;
}

static int option_value(int argc, char *argv[], int *index, const char *attached, const char **value,
                        const char *option, const char *name)
{
    if (attached)
    {
        *value = attached[0] == '=' ? attached + 1 : attached;
        if ((*value)[0] != '\0')
            return 1;
        fprintf(stderr, "%s: option '%s' requires an argument\n", name, option);
        return 0;
    }

    if (*index + 1 < argc && argv[*index + 1])
    {
        *value = argv[++(*index)];
        return 1;
    }

    fprintf(stderr, "%s: option '%s' requires an argument\n", name, option);
    return 0;
}

int parse_arguments(int argc, char *argv[], compiler_config_t *out_config)
{
    if (!out_config)
        return 0;

    out_config->mode = COMPILER_MODE_COMPILE;
    out_config->verbosity = COMPILER_VERBOSITY_NORMAL;
    out_config->outfile = "a.out";
    out_config->cc = "cc";
    out_config->infiles = NULL_ARRAY;
    array_create(char *, out_config->infiles);

    const char *name = program_name(argc, argv);
    int options_enabled = 1;

    for (int i = 1; i < argc; ++i)
    {
        char *arg = argv[i];
        if (!arg)
            continue;

        if (options_enabled && strcmp(arg, "--") == 0)
        {
            options_enabled = 0;
            continue;
        }

        if (!options_enabled || arg[0] != '-' || arg[1] == '\0')
        {
            add_input(out_config, arg);
            continue;
        }

        if (arg[1] == '-')
        {
            const char *equals = strchr(arg, '=');
            size_t option_length = equals ? (size_t)(equals - arg) : strlen(arg);
            const char *attached = equals ? equals + 1 : NULL;
            const char *value = NULL;

            if (option_length == 6 && strncmp(arg, "--help", option_length) == 0)
                out_config->mode = COMPILER_MODE_HELP;
            else if (option_length == 9 && strncmp(arg, "--version", option_length) == 0)
                out_config->mode = COMPILER_MODE_VERSION;
            else if (option_length == 9 && strncmp(arg, "--verbose", option_length) == 0)
                out_config->verbosity = COMPILER_VERBOSITY_VERBOSE;
            else if (option_length == 7 && strncmp(arg, "--quiet", option_length) == 0)
                out_config->verbosity = COMPILER_VERBOSITY_QUIET;
            else if (option_length == 7 && strncmp(arg, "--debug", option_length) == 0)
                out_config->verbosity = COMPILER_VERBOSITY_DEBUG;
            else if (option_length == 8 && strncmp(arg, "--output", option_length) == 0)
            {
                if (!option_value(argc, argv, &i, attached, &value, "--output", name) ||
                    !set_output(out_config, value, name))
                    return 0;
            }
            else if (option_length == 4 && strncmp(arg, "--cc", option_length) == 0)
            {
                if (!option_value(argc, argv, &i, attached, &value, "--cc", name) || !value[0])
                {
                    fprintf(stderr, "%s: option '--cc' requires a program name\n", name);
                    return 0;
                }
                out_config->cc = value;
            }
            else if (option_length == 15 && strncmp(arg, "--emit-assembly", option_length) == 0)
                out_config->mode = COMPILER_MODE_ASSEMBLY;
            else if (option_length == 11 && strncmp(arg, "--emit-hlir", option_length) == 0)
                out_config->mode = COMPILER_MODE_HLIR;
            else if (option_length == 11 && strncmp(arg, "--log-level", option_length) == 0)
            {
                if (!option_value(argc, argv, &i, attached, &value, "--log-level", name) ||
                    !set_log_level(out_config, value, name))
                    return 0;
            }
            else
            {
                fprintf(stderr, "%s: unrecognized option '%s'\n", name, arg);
                return 0;
            }

            if (attached && !((option_length == 8 && strncmp(arg, "--output", option_length) == 0) ||
                              (option_length == 4 && strncmp(arg, "--cc", option_length) == 0) ||
                              (option_length == 11 && strncmp(arg, "--log-level", option_length) == 0)))
            {
                fprintf(stderr, "%s: option '%.*s' does not take a value\n", name, (int)option_length, arg);
                return 0;
            }
            continue;
        }

        for (size_t j = 1; arg[j] != '\0'; ++j)
        {
            const char *value = NULL;
            switch (arg[j])
            {
            case 'h':
                out_config->mode = COMPILER_MODE_HELP;
                break;
            case 'V':
            case 'm':
                out_config->mode = COMPILER_MODE_VERSION;
                break;
            case 'a':
                out_config->mode = COMPILER_MODE_ASSEMBLY;
                break;
            case 'c':
                out_config->mode = COMPILER_MODE_OBJECT;
                break;
            case 'S':
                out_config->mode = COMPILER_MODE_ASSEMBLY;
                break;
            case 'q':
                out_config->verbosity = COMPILER_VERBOSITY_QUIET;
                break;
            case 'v':
                out_config->verbosity = COMPILER_VERBOSITY_VERBOSE;
                break;
            case 'o':
                if (!option_value(argc, argv, &i, arg[j + 1] ? arg + j + 1 : NULL, &value, "-o", name) ||
                    !set_output(out_config, value, name))
                    return 0;
                j = strlen(arg) - 1;
                break;
            default:
                fprintf(stderr, "%s: unrecognized option '-%c'\n", name, arg[j]);
                return 0;
            }
        }
    }

    if (out_config->mode == COMPILER_MODE_OBJECT && !out_config->output_specified)
        out_config->outfile = "a.o";
    else if (out_config->mode == COMPILER_MODE_HLIR && !out_config->output_specified)
        out_config->outfile = "a.hlir";

    if (out_config->mode == COMPILER_MODE_HLIR && array_size(out_config->infiles) > 1)
    {
        fprintf(stderr, "%s: --emit-hlir accepts one input file at a time\n", name);
        return 0;
    }

    if ((out_config->mode == COMPILER_MODE_COMPILE || out_config->mode == COMPILER_MODE_ASSEMBLY ||
         out_config->mode == COMPILER_MODE_HLIR) &&
        array_size(out_config->infiles) == 0)
    {
        fprintf(stderr, "%s: no input files\n", name);
        fprintf(stderr, "Try '%s --help' for usage.\n", name);
        return 0;
    }

    return 1;
}

void free_argument_config(compiler_config_t *config)
{
    if (config && config->infiles)
        array_free(config->infiles);
}
