#include "hlir/verifier.h"

#include <string.h>

static void report(hlir_diagnostics_t *out, hlir_severity_t severity, hlir_diagnostic_code_t code, const char *message)
{
    hlir_diagnostic_t diagnostic = {severity, code, message};
    array_push(out->items, diagnostic);
    if (severity > out->highest_severity)
        out->highest_severity = severity;
}

void hlir_diagnostics_init(hlir_diagnostics_t *diagnostics)
{
    ASSERT(diagnostics);
    array_create(hlir_diagnostic_t, diagnostics->items);
    diagnostics->highest_severity = HLIR_SEVERITY_NONE;
}

void hlir_diagnostics_clear(hlir_diagnostics_t *diagnostics)
{
    ASSERT(diagnostics && diagnostics->items);
    array_clear(diagnostics->items);
    diagnostics->highest_severity = HLIR_SEVERITY_NONE;
}

void hlir_diagnostics_free(hlir_diagnostics_t *diagnostics)
{
    ASSERT(diagnostics && diagnostics->items);
    array_free(diagnostics->items);
    diagnostics->highest_severity = HLIR_SEVERITY_NONE;
}

static int belongs_to(const ir_function_t *function, const ir_block_t *target)
{
    for (size_t i = 0; i < array_size(function->blocks); i++)
        if (function->blocks[i] == target)
            return 1;
    return 0;
}

static int verify_inst(ir_inst_t *inst, ir_function_t *function, hlir_diagnostics_t *out)
{
    if (!inst)
    {
        report(out, HLIR_SEVERITY_FATAL, HLIR_DIAG_NULL_ENTRY, "instruction array contains a null entry");
        return 0;
    }
    switch (inst->opcode)
    {
    case IR_ADD:
    case IR_SUB:
    case IR_MUL:
    case IR_DIV:
    case IR_REM:
    case IR_CMP_EQ:
    case IR_CMP_NE:
    case IR_CMP_LT:
    case IR_CMP_LE:
    case IR_CMP_GT:
    case IR_CMP_GE:
        if (!inst->binary.lhs || !inst->binary.rhs)
            report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_MISSING_OPERAND, "binary instruction is missing an operand");
        if ((inst->opcode == IR_DIV || inst->opcode == IR_REM) && inst->binary.rhs &&
            inst->binary.rhs->kind == IR_VALUE_CONSTANT && ((ir_constant_t *)inst->binary.rhs)->value == 0)
            report(out, HLIR_SEVERITY_WARNING, HLIR_DIAG_DIVISION_BY_ZERO, "division or remainder by constant zero");
        break;
    case IR_LOAD:
        if (!inst->load.address)
            report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_MISSING_OPERAND, "load has no address");
        break;
    case IR_STORE:
        if (!inst->store.address || !inst->store.value)
            report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_MISSING_OPERAND, "store is missing an operand");
        break;
    case IR_WRITE:
        if (!inst->write.target || !inst->write.value)
            report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_MISSING_OPERAND, "write is missing an operand");
        break;
    case IR_ALLOCA:
        break;
    case IR_CALL:
        if (!inst->call.callee)
            report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_MISSING_OPERAND, "call has no callee");
        if (!inst->call.arguments)
            report(out, HLIR_SEVERITY_FATAL, HLIR_DIAG_NULL_ARRAY, "call argument array is null");
        break;
    case IR_PHI:
        if (!inst->phi.incomings)
            report(out, HLIR_SEVERITY_FATAL, HLIR_DIAG_NULL_ARRAY, "phi incoming array is null");
        else
            for (size_t i = 0; i < array_size(inst->phi.incomings); i++)
            {
                ir_incoming_t *incoming = inst->phi.incomings[i];
                if (!incoming || !incoming->value || !incoming->predecessor)
                    report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_MISSING_OPERAND, "phi incoming is incomplete");
                else if (!belongs_to(function, incoming->predecessor))
                    report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_INVALID_BRANCH_TARGET,
                           "phi predecessor is outside its function");
            }
        break;
    case IR_BR:
        if (!inst->br.target)
            report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_MISSING_OPERAND, "branch has no target");
        else if (!belongs_to(function, inst->br.target))
            report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_INVALID_BRANCH_TARGET, "branch target is outside its function");
        break;
    case IR_COND_BR:
        if (!inst->cond_br.condition || !inst->cond_br.true_block || !inst->cond_br.false_block)
            report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_MISSING_OPERAND,
                   "conditional branch is missing an operand or target");
        else if (!belongs_to(function, inst->cond_br.true_block) || !belongs_to(function, inst->cond_br.false_block))
            report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_INVALID_BRANCH_TARGET,
                   "conditional branch target is outside its function");
        break;
    case IR_RET:
        break;
    default:
        report(out, HLIR_SEVERITY_FATAL, HLIR_DIAG_INVALID_OPCODE, "instruction has an unknown opcode");
        return 0;
    }
    return out->highest_severity != HLIR_SEVERITY_FATAL;
}

hlir_severity_t verify_hlir(ir_module_t *module, hlir_diagnostics_t *out)
{
    ASSERT(out && out->items);
    hlir_diagnostics_clear(out);
    if (!module)
    {
        report(out, HLIR_SEVERITY_FATAL, HLIR_DIAG_NULL_ENTRY, "module pointer is null");
        return out->highest_severity;
    }
    if (!module->functions)
    {
        report(out, HLIR_SEVERITY_FATAL, HLIR_DIAG_NULL_ARRAY, "module function array is null");
        return out->highest_severity;
    }
    if (!module->globals)
    {
        report(out, HLIR_SEVERITY_FATAL, HLIR_DIAG_NULL_ARRAY, "module global array is null");
        return out->highest_severity;
    }
    for (size_t g = 0; g < array_size(module->globals); g++)
    {
        ir_global_t *global = module->globals[g];
        if (!global)
        {
            report(out, HLIR_SEVERITY_FATAL, HLIR_DIAG_NULL_ENTRY, "module contains a null global");
            return out->highest_severity;
        }
        if (global->value.kind != IR_VALUE_GLOBAL || !global->value.type)
            report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_MISSING_OPERAND, "global has an invalid value kind or no type");
    }
    for (size_t f = 0; f < array_size(module->functions); f++)
    {
        ir_function_t *function = module->functions[f];
        if (!function)
        {
            report(out, HLIR_SEVERITY_FATAL, HLIR_DIAG_NULL_ENTRY, "module contains a null function");
            return out->highest_severity;
        }
        if (!function->blocks)
        {
            report(out, HLIR_SEVERITY_FATAL, HLIR_DIAG_NULL_ARRAY, "function block array is null");
            return out->highest_severity;
        }
        if (function->module != module)
            report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_PARENT_MISMATCH,
                   "function parent pointer does not refer to the containing module");
        if (function->value.kind != IR_VALUE_FUNCTION || !function->value.type)
            report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_MISSING_OPERAND,
                   "function value has an invalid kind or no type");
        for (size_t b = 0; b < array_size(function->blocks); b++)
        {
            ir_block_t *block = function->blocks[b];
            if (!block)
            {
                report(out, HLIR_SEVERITY_FATAL, HLIR_DIAG_NULL_ENTRY, "function contains a null block");
                return out->highest_severity;
            }
            if (!block->instructions)
            {
                report(out, HLIR_SEVERITY_FATAL, HLIR_DIAG_NULL_ARRAY, "block instruction array is null");
                return out->highest_severity;
            }
            if (block->function != function)
                report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_PARENT_MISMATCH,
                       "block parent pointer does not refer to its containing function");
            for (size_t i = 0; i < array_size(block->instructions); i++)
                if (!verify_inst(block->instructions[i], function, out))
                    return out->highest_severity;
            if (!block->terminator)
                report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_EMPTY_TERMINATOR, "block is missing its terminator");
            else if (block->terminator->opcode != IR_BR && block->terminator->opcode != IR_COND_BR &&
                     block->terminator->opcode != IR_RET)
                report(out, HLIR_SEVERITY_ERROR, HLIR_DIAG_INVALID_TERMINATOR,
                       "block terminator is not a terminator opcode");
            else if (!verify_inst(block->terminator, function, out))
                return out->highest_severity;
            if (out->highest_severity == HLIR_SEVERITY_FATAL)
                return out->highest_severity;
        }
    }
    return out->highest_severity;
}
