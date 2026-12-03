#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "deuterium/cli/arguments.h"
#include "deuterium/targets/x86_64.h"
#include "deuterium/frontend/error.h"
#include "logger.h"
#include "deuterium/frontend/parser.h"
#include "deuterium/frontend/printer.h"
#include "deuterium/frontend/sema.h"
#include "deuterium/frontend/lowering.h"
#include "hlir/printer.h"
#include "hlir/verifier.h"

#ifndef DEUTERIUM_VERSION
#define DEUTERIUM_VERSION "0.1.0"
#endif

static int config_initialized;
static compiler_config_t g_config;

compiler_config_t *get_global_config(void)
{
    return config_initialized ? &g_config : NULL;
}

static char *read_file(const char *filepath, size_t *out_size)
{
    FILE *file = fopen(filepath, "rb");
    if (!file)
    {
        log_error("cannot open '%s': %s", filepath, strerror(errno));
        return NULL;
    }

    if (fseek(file, 0, SEEK_END) != 0)
    {
        log_error("cannot seek in '%s': %s", filepath, strerror(errno));
        fclose(file);
        return NULL;
    }

    long length = ftell(file);
    if (length < 0 || (uintmax_t)length >= SIZE_MAX)
    {
        log_error("cannot determine a supported size for '%s'", filepath);
        fclose(file);
        return NULL;
    }

    if (fseek(file, 0, SEEK_SET) != 0)
    {
        log_error("cannot seek in '%s': %s", filepath, strerror(errno));
        fclose(file);
        return NULL;
    }

    size_t size = (size_t)length;
    char *content = malloc(size + 1);
    if (!content)
    {
        log_error("cannot allocate memory for '%s'", filepath);
        fclose(file);
        return NULL;
    }

    if (fread(content, 1, size, file) != size)
    {
        log_error("cannot read '%s': %s", filepath, ferror(file) ? strerror(errno) : "unexpected end of file");
        free(content);
        fclose(file);
        return NULL;
    }
    content[size] = '\0';
    *out_size = size;

    if (fclose(file) != 0)
    {
        log_error("cannot close '%s': %s", filepath, strerror(errno));
        free(content);
        return NULL;
    }

    return content;
}

static void debug_print_ast(const char *label, const AST_node_t *ast)
{
    if (g_config.verbosity != COMPILER_VERBOSITY_DEBUG)
        return;

    log_debug("%s", label);
    printer_set_stream(stderr);
    print_AST(ast);
    printer_set_stream(NULL);
}

static void debug_print_scope(const scope_t *scope)
{
    if (g_config.verbosity != COMPILER_VERBOSITY_DEBUG)
        return;

    log_debug("symbol table:");
    printer_set_stream(stderr);
    print_scope_tree(scope);
    printer_set_stream(NULL);
}

static void debug_print_ir(ir_module_t *module)
{
    if (g_config.verbosity != COMPILER_VERBOSITY_DEBUG)
        return;

    log_debug("high-level IR:");
    printer_set_stream(stderr);
    print_hlir(module);
    printer_set_stream(NULL);
}

static ir_module_t *deserialize_buffer(const char *filepath, const char *content, size_t content_size)
{
    FILE *stream = tmpfile();
    if (!stream)
    {
        log_error("cannot create temporary input stream for '%s': %s", filepath, strerror(errno));
        return NULL;
    }

    if (fwrite(content, 1, content_size, stream) != content_size || fseek(stream, 0, SEEK_SET) != 0)
    {
        log_error("cannot prepare serialized HLIR input '%s'", filepath);
        fclose(stream);
        return NULL;
    }

    ir_module_t *module = ir_module_deserialize(stream);
    fclose(stream);
    if (!module)
        log_error("'%s' has the HLIR magic number but is not a supported serialized module", filepath);
    return module;
}

static int report_input_verification(ir_module_t *module, const char *filepath)
{
    hlir_diagnostics_t diagnostics;
    hlir_diagnostics_init(&diagnostics);
    hlir_severity_t verification = verify_hlir(module, &diagnostics);
    for (size_t i = 0; i < array_size(diagnostics.items); i++)
    {
        const hlir_diagnostic_t *diagnostic = &diagnostics.items[i];
        if (diagnostic->severity == HLIR_SEVERITY_WARNING)
            log_warn("HLIR verifier for '%s': %s", filepath, diagnostic->message);
        else if (diagnostic->severity == HLIR_SEVERITY_ERROR || diagnostic->severity == HLIR_SEVERITY_FATAL)
            log_error("HLIR verifier for '%s': %s", filepath, diagnostic->message);
    }
    hlir_diagnostics_free(&diagnostics);
    return verification < HLIR_SEVERITY_ERROR;
}

static int compile_unit(const char *filepath, const char *content, size_t content_size, FILE *compiler_output)
{
    log_info("processing '%s'", filepath);
    log_debug("loaded %zu bytes from '%s'", content_size, filepath);

    if (ir_module_has_serialization_magic(content, content_size))
    {
        ir_module_t *module = deserialize_buffer(filepath, content, content_size);
        if (!module)
            return 0;
        if (!report_input_verification(module, filepath))
            return 0;

        if (g_config.mode == COMPILER_MODE_HLIR)
        {
            if (ir_module_serialize(compiler_output, module))
            {
                log_error("failed to write serialized HLIR for '%s'", filepath);
                return 0;
            }
        }
        else
        {
            log_info("generating x86-64 assembly from HLIR");
            x86_64_assembly_print_to(compiler_output, module);
            if (ferror(compiler_output))
            {
                log_error("failed while generating assembly for '%s'", filepath);
                return 0;
            }
        }
        return 1;
    }

    init_errors(filepath, content);
    init_lexer();
    tokstream_init(content);

    log_info("parsing");
    log_debug("entering lexer and parser phase");
    AST_node_t *ast = parse();
    if (has_errors())
    {
        emit_errors();
        return 0;
    }
    log_debug("parser produced a %s root", ast ? AST_node_type_to_string(ast->type) : "null");
    debug_print_ast("parsed syntax tree:", ast);

    log_info("checking declarations and types");
    log_debug("entering semantic analysis phase");
    create_scopes(ast);
    if (has_errors())
    {
        emit_errors();
        free_scopes();
        return 0;
    }
    debug_print_ast("typed syntax tree:", ast);

    log_info("lowering to high-level IR");
    log_debug("desugaring typed syntax tree");
    desugar_typed_AST(ast);
    debug_print_ast("desugared syntax tree:", ast);

    scope_t *scope = get_global_scope();
    debug_print_scope(scope);
    log_debug("generating high-level IR");
    ir_module_t *module = generate_high_level_ir(scope);
    log_debug("IR contains %zu function(s) and %zu global(s)", array_size(module->functions),
              array_size(module->globals));
    debug_print_ir(module);

    log_info("lowering high-level IR to SSA");
    ssa_pass(module);
    debug_print_ir(module);

    hlir_diagnostics_t diagnostics;
    hlir_diagnostics_init(&diagnostics);
    hlir_severity_t verification = verify_hlir(module, &diagnostics);
    for (size_t i = 0; i < array_size(diagnostics.items); i++)
    {
        const hlir_diagnostic_t *diagnostic = &diagnostics.items[i];
        if (diagnostic->severity == HLIR_SEVERITY_WARNING)
            log_warn("HLIR verifier: %s", diagnostic->message);
        else if (diagnostic->severity == HLIR_SEVERITY_ERROR || diagnostic->severity == HLIR_SEVERITY_FATAL)
            log_error("HLIR verifier: %s", diagnostic->message);
    }
    ASSERT_MSG(verification < HLIR_SEVERITY_ERROR, "compiler generated invalid HLIR");
    hlir_diagnostics_free(&diagnostics);

    if (g_config.mode == COMPILER_MODE_HLIR)
    {
        if (ir_module_serialize(compiler_output, module))
        {
            log_error("failed to write serialized HLIR for '%s'", filepath);
            free_scopes();
            return 0;
        }
    }
    else
    {
        log_info("generating x86-64 assembly");
        x86_64_assembly_print_to(compiler_output, module);
        if (ferror(compiler_output))
        {
            log_error("failed while generating assembly for '%s'", filepath);
            free_scopes();
            return 0;
        }
    }

    free_scopes();
    return 1;
}

static int copy_stream(FILE *source, FILE *destination)
{
    char buffer[8192];
    size_t count;
    while ((count = fread(buffer, 1, sizeof(buffer), source)) > 0)
    {
        if (fwrite(buffer, 1, count, destination) != count)
            return 0;
    }
    return !ferror(source) && !ferror(destination);
}

static int invoke_gnu_toolchain(FILE *assembly, const char *cc, const char *output, int link)
{
    char path[] = "/tmp/deuterium-asm-XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0)
    {
        log_error("cannot create temporary assembly file: %s", strerror(errno));
        return 0;
    }
    FILE *temporary = fdopen(fd, "wb");
    if (!temporary)
    {
        log_error("cannot open temporary assembly file: %s", strerror(errno));
        close(fd);
        unlink(path);
        return 0;
    }
    if (fflush(assembly) != 0 || fseek(assembly, 0, SEEK_SET) != 0 || !copy_stream(assembly, temporary) ||
        fclose(temporary) != 0)
    {
        log_error("failed to write temporary assembly file");
        unlink(path);
        return 0;
    }

    pid_t child = fork();
    if (child == 0)
    {
        if (link)
            execlp(cc, cc, "-x", "assembler", path, "-o", output, (char *)NULL);
        else
            execlp(cc, cc, "-c", "-x", "assembler", path, "-o", output, (char *)NULL);
        fprintf(stderr, "deuterium: cannot run '%s': %s\n", cc, strerror(errno));
        _exit(127);
    }
    int status = 0;
    if (child < 0 || waitpid(child, &status, 0) < 0)
    {
        log_error("failed to wait for GNU toolchain: %s", strerror(errno));
        unlink(path);
        return 0;
    }
    unlink(path);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
    {
        log_error("GNU toolchain failed");
        return 0;
    }
    return 1;
}

static log_level_t to_log_level(compiler_verbosity_t verbosity)
{
    switch (verbosity)
    {
    case COMPILER_VERBOSITY_QUIET:
        return LOG_LEVEL_QUIET;
    case COMPILER_VERBOSITY_NORMAL:
        return LOG_LEVEL_NORMAL;
    case COMPILER_VERBOSITY_VERBOSE:
        return LOG_LEVEL_VERBOSE;
    case COMPILER_VERBOSITY_DEBUG:
        return LOG_LEVEL_DEBUG;
    }
    return LOG_LEVEL_NORMAL;
}

int main(int argc, char *argv[])
{
    if (!parse_arguments(argc, argv, &g_config))
    {
        free_argument_config(&g_config);
        return EXIT_FAILURE;
    }

    if (g_config.mode == COMPILER_MODE_HELP)
    {
        print_usage(stdout, argc > 0 && argv[0] ? argv[0] : "deuterium");
        free_argument_config(&g_config);
        return EXIT_SUCCESS;
    }

    if (g_config.mode == COMPILER_MODE_VERSION)
    {
        printf("deuterium %s\n", DEUTERIUM_VERSION);
        free_argument_config(&g_config);
        return EXIT_SUCCESS;
    }

    config_initialized = 1;
    log_set_level(to_log_level(g_config.verbosity));

    size_t input_count = array_size(g_config.infiles);
    char **contents = calloc(input_count, sizeof(*contents));
    size_t *content_sizes = calloc(input_count, sizeof(*content_sizes));
    if (!contents || !content_sizes)
    {
        log_error("cannot allocate input file list");
        free(contents);
        free(content_sizes);
        free_argument_config(&g_config);
        return EXIT_FAILURE;
    }

    int success = 1;
    for (size_t i = 0; i < input_count; ++i)
    {
        if (strcmp(g_config.outfile, "-") != 0 && strcmp(g_config.outfile, g_config.infiles[i]) == 0)
        {
            log_error("output path '%s' is also an input file", g_config.outfile);
            success = 0;
            break;
        }

        contents[i] = read_file(g_config.infiles[i], &content_sizes[i]);
        if (!contents[i])
            success = 0;
    }

    FILE *compiler_output = NULL;
    if (success)
    {
        compiler_output = tmpfile();
        if (!compiler_output)
        {
            log_error("cannot create temporary output stream: %s", strerror(errno));
            success = 0;
        }
    }

    for (size_t i = 0; success && i < input_count; ++i)
        success = compile_unit(g_config.infiles[i], contents[i], content_sizes[i], compiler_output);

    FILE *destination = NULL;
    int close_destination = 0;
    int file_output_mode = g_config.mode == COMPILER_MODE_ASSEMBLY || g_config.mode == COMPILER_MODE_HLIR;
    if (success && file_output_mode)
    {
        if (strcmp(g_config.outfile, "-") == 0)
            destination = stdout;
        else
        {
            destination = fopen(g_config.outfile, "wb");
            if (!destination)
            {
                log_error("cannot create '%s': %s", g_config.outfile, strerror(errno));
                success = 0;
            }
            else
                close_destination = 1;
        }
    }

    if (success && file_output_mode &&
        (fflush(compiler_output) != 0 || fseek(compiler_output, 0, SEEK_SET) != 0 ||
         !copy_stream(compiler_output, destination)))
    {
        log_error("failed while writing output");
        success = 0;
    }

    if (success && file_output_mode && !close_destination && fflush(destination) != 0)
    {
        log_error("failed while writing to standard output");
        success = 0;
    }

    if (close_destination && fclose(destination) != 0)
    {
        log_error("failed to close output '%s': %s", g_config.outfile, strerror(errno));
        success = 0;
    }
    if (success && (g_config.mode == COMPILER_MODE_COMPILE || g_config.mode == COMPILER_MODE_OBJECT))
    {
        if (strcmp(g_config.outfile, "-") == 0)
        {
            log_error("an executable output path is required (use -S to emit assembly to stdout)");
            success = 0;
        }
        else
            success = invoke_gnu_toolchain(compiler_output, g_config.cc, g_config.outfile,
                                           g_config.mode == COMPILER_MODE_COMPILE);
    }
    if (compiler_output)
        fclose(compiler_output);
    for (size_t i = 0; i < input_count; ++i)
        free(contents[i]);
    free(contents);
    free(content_sizes);
    free_argument_config(&g_config);

    if (success)
    {
        const char *output_kind = "executable";
        if (g_config.mode == COMPILER_MODE_ASSEMBLY)
            output_kind = "assembly";
        else if (g_config.mode == COMPILER_MODE_HLIR)
            output_kind = "HLIR";
        log_info("wrote %s to '%s'", output_kind, g_config.outfile);
    }
    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
