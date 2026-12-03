#pragma once

#include "array.h"
#include "hlir/hlir.h"

typedef enum
{
    HLIR_SEVERITY_NONE,
    HLIR_SEVERITY_WARNING,
    HLIR_SEVERITY_ERROR,
    HLIR_SEVERITY_FATAL
} hlir_severity_t;

typedef enum
{
    HLIR_DIAG_EMPTY_TERMINATOR,
    HLIR_DIAG_INVALID_TERMINATOR,
    HLIR_DIAG_NULL_ARRAY,
    HLIR_DIAG_NULL_ENTRY,
    HLIR_DIAG_INVALID_OPCODE,
    HLIR_DIAG_MISSING_OPERAND,
    HLIR_DIAG_INVALID_BRANCH_TARGET,
    HLIR_DIAG_DIVISION_BY_ZERO,
    HLIR_DIAG_PARENT_MISMATCH
} hlir_diagnostic_code_t;

typedef struct
{
    hlir_severity_t severity;
    hlir_diagnostic_code_t code;
    const char *message;
} hlir_diagnostic_t;

typedef struct
{
    array_t(hlir_diagnostic_t) items;
    hlir_severity_t highest_severity;
} hlir_diagnostics_t;

void hlir_diagnostics_init(hlir_diagnostics_t *diagnostics);
void hlir_diagnostics_clear(hlir_diagnostics_t *diagnostics);
void hlir_diagnostics_free(hlir_diagnostics_t *diagnostics);
hlir_severity_t verify_hlir(ir_module_t *module, hlir_diagnostics_t *diagnostics);
