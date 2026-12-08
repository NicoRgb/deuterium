#include "deuterium/targets/x86_64.h"
#include "deuterium/targets/machine.h"
#include "logger.h"

#include <inttypes.h>
#include <stdlib.h>

static const char *register_names[X86_64_REG_COUNT] = {"rax", "rbx", "rcx", "rdx", "rsi", "rdi", "r8",
                                                       "r9",  "r10", "r11", "r12", "r13", "r14", "r15"};

static void emit_register(FILE *out, x86_64_reg_t reg)
{
    fprintf(out, "%%%s", register_names[reg]);
}

static void find_interval_and_emit(FILE *out, x86_64_register_allocation_t *allocation, x86_64_vreg_t vreg)
{
    const x86_64_live_interval_t *src = x86_64_find_interval(allocation, vreg);
    ASSERT(src && src->location == X86_64_LOCATION_REGISTER);
    emit_register(out, src->assigned.reg);
}

static void emit_constant(FILE *out, int64_t constant)
{
    fprintf(out, "$%" PRId64, constant);
}

static void emit_value(FILE *out, x86_64_register_allocation_t *allocation, x86_64_value_t *value)
{
    if (value->kind == X86_64_VALUE_KIND_CONSTANT)
        emit_constant(out, value->constant);
    else
        find_interval_and_emit(out, allocation, value->vreg);
}

static void emit_machine_location(FILE *out, x86_64_register_allocation_t *allocation,
                                  x86_64_machine_location_t *location)
{
    switch (location->kind)
    {
    case X86_64_LOCATION_VREG:
        find_interval_and_emit(out, allocation, location->value.vreg);
        break;
    case X86_64_MACHINE_LOCATION_REGISTER:
        emit_register(out, location->value.reg);
        break;
    case X86_64_MACHINE_LOCATION_STACK_SLOT:
    default:
        ASSERT(0);
    }
}

static void emit_instruction(FILE *out, x86_64_register_allocation_t *allocation, x86_64_inst_t *inst)
{
    switch (inst->instruction)
    {
    case X86_64_INST_RET:
        fputs("\tret\n", out);
        break;
    case X86_64_INST_MOV:
        fputs("\tmovq\t", out);
        emit_value(out, allocation, inst->mov.value);
        fputs(", ", out);
        emit_machine_location(out, allocation, &inst->mov.destination);
        fputs("\n", out);

        break;

    case X86_64_INST_ADD:
        fputs("\taddq\t", out);
        emit_value(out, allocation, inst->binary.lhs);
        fputs(", ", out);
        emit_value(out, allocation, inst->binary.rhs);
        fputs("\n", out);

        break;

    case X86_64_INST_SUB:
        fputs("\tsubq\t", out);
        emit_value(out, allocation, inst->binary.lhs);
        fputs(", ", out);
        emit_value(out, allocation, inst->binary.rhs);
        fputs("\n", out);
        break;

    case X86_64_INST_MUL:
        fputs("\timulq\t", out);
        emit_value(out, allocation, inst->binary.lhs);
        fputs(", ", out);
        emit_value(out, allocation, inst->binary.rhs);
        fputs("\n", out);
        break;

    case X86_64_INST_DIV:
        fputs("\tmovq\t", out);
        emit_value(out, allocation, inst->binary.lhs);
        fputs(", %rax\n\tcqto\n\tidivq\t", out);
        ASSERT(inst->binary.rhs->kind == X86_64_VALUE_KIND_VREG);
        emit_value(out, allocation, inst->binary.rhs);
        fputs("\n\tmovq\t%rax, ", out);
        emit_value(out, allocation, inst->binary.rhs);
        fputs("\n", out);
        break;

    case X86_64_INST_REM:
        fputs("\tmovq\t", out);
        emit_value(out, allocation, inst->binary.lhs);
        fputs(", %rax\n\tcqto\n\tidivq\t", out);
        ASSERT(inst->binary.rhs->kind == X86_64_VALUE_KIND_VREG);
        emit_value(out, allocation, inst->binary.rhs);
        fputs("\n\tmovq\t%rdx, ", out);
        emit_value(out, allocation, inst->binary.rhs);
        fputs("\n", out);
        break;

    default:
        ASSERT(0);
    }
}

void x86_64_assembly_print_to(FILE *out, ir_module_t *ir)
{
    ASSERT(out && ir);
    x86_64_module_t *module = select_instructions(ir);
    fputs(".text\n", out);
    for (size_t f = 0; f < static_array_size(module->functions); f++)
    {
        x86_64_function_t *fn = module->functions[f];
        x86_64_register_allocation_t *allocation = x86_64_allocate_registers(fn);
        x86_64_lower_frame(allocation);
        fprintf(out, ".globl %s\n%s:\n", fn->name, fn->name);
        for (size_t b = 0; b < static_array_size(fn->labels); b++)
            for (size_t i = 0; i < static_array_size(fn->labels[b]->instructions); i++)
                emit_instruction(out, allocation, fn->labels[b]->instructions[i]);
    }
    fputs(".section .note.GNU-stack,\"\",@progbits\n", out);
    arena_reset(&x86_64_asm_arena);
}

void x86_64_assembly_print(ir_module_t *module)
{
    x86_64_assembly_print_to(stdout, module);
}
