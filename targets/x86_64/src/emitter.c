#include "deuterium/targets/x86_64.h"
#include "deuterium/targets/machine.h"

#include <inttypes.h>
#include <stdlib.h>

static const char *register_names[X86_64_REG_COUNT] = {
    "rax", "rbx", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15"};

static void emit_instruction(FILE *out, x86_64_register_allocation_t *allocation, x86_64_inst_t *inst)
{
    switch (inst->instruction)
    {
    case X86_64_INST_RET:
        fputs("\tret\n", out);
        break;
    case X86_64_INST_MOV:
        fputs("\tmovq\t", out);
        if (inst->mov.value->kind == X86_64_VALUE_KIND_CONSTANT)
            fprintf(out, "$%" PRId64, inst->mov.value->constant);
        else
        {
            const x86_64_live_interval_t *src = x86_64_find_interval(allocation, inst->mov.value->vreg);
            ASSERT(src && src->location == X86_64_LOCATION_REGISTER);
            fprintf(out, "%%%s", register_names[src->assigned.reg]);
        }
        if (inst->mov.destination.kind == X86_64_MACHINE_LOCATION_REGISTER)
            fprintf(out, ", %%%s\n", register_names[inst->mov.destination.value.reg]);
        else
            ASSERT(0);
        break;
    case X86_64_INST_ADD:
    case X86_64_INST_SUB:
    case X86_64_INST_MUL:
    case X86_64_INST_DIV:
    case X86_64_INST_REM:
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

void x86_64_assembly_print(ir_module_t *module) { x86_64_assembly_print_to(stdout, module); }
