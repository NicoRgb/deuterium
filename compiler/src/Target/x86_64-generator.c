#include "asm.h"
#include "strutils.h"
#include "external/arena.h"

#include <inttypes.h>
#include <stdio.h>

static Arena x86_64_asm_arena = {0};

static void *asm_alloc(size_t size)
{
    void *res = arena_alloc(&x86_64_asm_arena, size);
    if (!res)
    {
        log_error("failed to allocate memory");
        exit(EXIT_FAILURE);
    }

    return res;
}

typedef uint32_t x86_64_vreg_t;

#define X86_64_VREG_INVALID UINT32_MAX

typedef enum
{
    X86_64_REG_RAX,
    X86_64_REG_RBX,
    X86_64_REG_RCX,
    X86_64_REG_RDX,
    X86_64_REG_RSI,
    X86_64_REG_RDI,
    X86_64_REG_R8,
    X86_64_REG_R9,
    X86_64_REG_R10,
    X86_64_REG_R11,
    X86_64_REG_R12,
    X86_64_REG_R13,
    X86_64_REG_R14,
    X86_64_REG_R15,

    X86_64_REG_COUNT
} x86_64_reg_t;

static const char *register_names[] = {"rax", "rbx", "rcx", "rdx", "rsi", "rdi", "r8",
                                       "r9",  "r10", "r11", "r12", "r13", "r14", "r15"};

typedef struct
{
    ir_value_id_t value;

    uint32_t start;
    uint32_t end;

    x86_64_reg_t reg;
    bool spilled;
} x86_64_live_interval_t;

typedef enum
{
    X86_64_VALUE_KIND_CONSTANT
} x86_64_value_kind_t;

typedef struct
{
    x86_64_value_kind_t kind;

    union
    {
        int64_t constant;
    };
} x86_64_value_t;

typedef enum
{
    INST_RET,
    INST_MOV
} x86_64_inst_type_t;

typedef struct
{
    x86_64_inst_type_t instruction;

    union
    {
        struct
        {
            x86_64_reg_t reg;
            x86_64_value_t *value;
        } mov;
    };
} x86_64_inst_t;

typedef struct
{
    struct _x86_64_function *function;
    static_array_t(x86_64_inst_t *) instructions;

    ir_block_id_t id;
} x86_64_label_t;

typedef struct _x86_64_function
{
    struct _x86_64_module *module;
    static_array_t(x86_64_label_t *) labels;

    const char *name;
} x86_64_function_t;

typedef struct _x86_64_module
{
    static_array_t(x86_64_function_t *) functions;
} x86_64_module_t;

static x86_64_inst_t *move_to_reg(x86_64_reg_t reg, ir_value_t *val)
{
    switch (val->kind)
    {
    case IR_VALUE_CONSTANT:
    {
        ir_constant_t *constant = (ir_constant_t *)val;

        x86_64_value_t *value = asm_alloc(sizeof(x86_64_value_t));
        value->constant = constant->value;

        x86_64_inst_t *res = asm_alloc(sizeof(x86_64_inst_t));
        res->instruction = INST_MOV;
        res->mov.value = value;
        res->mov.reg = reg;

        return res;
    }

    default:
        ASSERT(0);
    }

    return NULL;
}

static void x86_64_assembly_generate_instruction(ir_inst_t *inst, x86_64_label_t *label)
{
    ASSERT(inst);
    ASSERT(label);

    x86_64_inst_t *res = asm_alloc(sizeof(x86_64_inst_t));
    switch (inst->opcode)
    {
    case IR_RET:
    {
        array_push(label->instructions, move_to_reg(X86_64_REG_RAX, inst->ret.value));

        res->instruction = INST_RET;
        array_push(label->instructions, res);

        break;
    }
    default:
        ASSERT(0);
    }
}

static x86_64_label_t *x86_64_assembly_generate_label(ir_block_t *block, x86_64_function_t *function)
{
    ASSERT(block);
    ASSERT(function);

    x86_64_label_t *res = asm_alloc(sizeof(x86_64_label_t));
    res->function = function;
    res->id = block->id;
    static_array_create(x86_64_inst_t *, array_size(block->instructions) + 1, res->instructions);

    ir_inst_t *it;
    foreach (block->instructions, it)
        x86_64_assembly_generate_instruction(it, res);

    if (block->terminator)
        x86_64_assembly_generate_instruction(block->terminator, res);

    return res;
}

static x86_64_function_t *x86_64_assembly_generate_function(ir_function_t *function, x86_64_module_t *module)
{
    ASSERT(function);
    ASSERT(module);

    x86_64_function_t *res = asm_alloc(sizeof(x86_64_function_t));
    res->module = module;
    res->name = strdup(function->name);
    static_array_create(x86_64_label_t *, array_size(function->blocks), res->labels);

    ir_block_t *it;
    foreach (function->blocks, it)
        array_push(res->labels, x86_64_assembly_generate_label(it, res));

    return res;
}

x86_64_module_t *x86_64_assembly_generate_module(ir_module_t *module)
{
    ASSERT(module);

    x86_64_module_t *res = asm_alloc(sizeof(x86_64_module_t));
    static_array_create(x86_64_function_t *, array_size(module->functions), res->functions);

    ir_function_t *it;
    foreach (module->functions, it)
        array_push(res->functions, x86_64_assembly_generate_function(it, res));

    return res;
}

static void x86_64_assembly_print_value(FILE *stream, x86_64_value_t *val)
{
    switch (val->kind)
    {
    case X86_64_VALUE_KIND_CONSTANT:
    {
        fprintf(stream, "$%ld", val->constant);
        break;
    }
    default:
        ASSERT(0);
    }
}

static void x86_64_assembly_print_register(FILE *stream, x86_64_reg_t reg)
{
    fprintf(stream, "%%%s", register_names[reg]);
}

static void x86_64_assembly_print_instruction(FILE *stream, x86_64_inst_t *inst)
{
    ASSERT(inst);

    fprintf(stream, "\t");
    switch (inst->instruction)
    {
    case INST_RET:
        fprintf(stream, "ret");
        break;
    case INST_MOV:
        fprintf(stream, "mov\t");
        x86_64_assembly_print_value(stream, inst->mov.value);
        fprintf(stream, ", ");
        x86_64_assembly_print_register(stream, inst->mov.reg);
        break;

    default:
        ASSERT(0);
    }

    fprintf(stream, "\n");
}

static void x86_64_assembly_print_label(FILE *stream, x86_64_label_t *label)
{
    ASSERT(label);

    fprintf(stream, ".%" PRIu64 ":\n", label->id);
    x86_64_inst_t *it;
    foreach (label->instructions, it)
    {
        x86_64_assembly_print_instruction(stream, it);
    }
}

static void x86_64_assembly_print_function(FILE *stream, x86_64_function_t *function)
{
    ASSERT(function);

    fprintf(stream, ".global %s\n%s:\n", function->name, function->name);

    x86_64_label_t *it;
    foreach (function->labels, it)
    {
        x86_64_assembly_print_label(stream, it);
    }
}

static void x86_64_assembly_print_module(FILE *stream, x86_64_module_t *module)
{
    ASSERT(module);

    fprintf(stream, ".section .text\n\n");

    x86_64_function_t *it;
    foreach (module->functions, it)
    {
        x86_64_assembly_print_function(stream, it);
        fprintf(stream, "\n");
    }
}

void x86_64_assembly_print_to(FILE *stream, ir_module_t *module)
{
    ASSERT(stream);
    x86_64_module_t *as = x86_64_assembly_generate_module(module);
    x86_64_assembly_print_module(stream, as);
    // TODO: free
}

void x86_64_assembly_print(ir_module_t *module)
{
    x86_64_assembly_print_to(stdout, module);
}
