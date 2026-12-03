
#include "array.h"
#include "deuterium/targets/machine.h"

#include <string.h>

static x86_64_value_t *select_constant(ir_value_t *ir_value)
{
    ASSERT(ir_value);
    ASSERT(ir_value->kind == IR_VALUE_CONSTANT);

    ir_constant_t *constant = (ir_constant_t *)ir_value;
    x86_64_value_t *value = x86_64_asm_alloc(sizeof(*value));
    value->kind = X86_64_VALUE_KIND_CONSTANT;
    value->constant = constant->value;
    return value;
}

static x86_64_value_t *select_vreg(ir_value_t *ir_value)
{
    ASSERT(ir_value);
    ASSERT(ir_value->kind == IR_VALUE_PARAMETER || ir_value->kind == IR_VALUE_INSTRUCTION);
    ASSERT(ir_value->id <= UINT32_MAX);

    x86_64_value_t *value = x86_64_asm_alloc(sizeof(*value));
    value->kind = X86_64_VALUE_KIND_VREG;
    value->vreg = (x86_64_vreg_t)ir_value->id;
    return value;
}

static x86_64_value_t *select_value(ir_value_t *ir_value)
{
    ASSERT(ir_value);

    switch (ir_value->kind)
    {
    case IR_VALUE_CONSTANT:
        return select_constant(ir_value);
    case IR_VALUE_PARAMETER:
    case IR_VALUE_INSTRUCTION:
        return select_vreg(ir_value);
    case IR_VALUE_GLOBAL:
    case IR_VALUE_FUNCTION:
    case IR_VALUE_LOCAL:
    default:
        ASSERT(0);
        return NULL;
    }
}

static x86_64_inst_type_t select_binary_opcode(ir_opcode_t opcode)
{
    switch (opcode)
    {
    case IR_ADD:
        return X86_64_INST_ADD;
    case IR_SUB:
        return X86_64_INST_SUB;
    case IR_MUL:
        return X86_64_INST_MUL;
    case IR_DIV:
        return X86_64_INST_DIV;
    case IR_REM:
        return X86_64_INST_REM;
    default:
        ASSERT(0);
        return X86_64_INST_ADD;
    }
}

static void select_binary_instruction(ir_inst_t *ir_inst, x86_64_label_t *label)
{
    ASSERT(ir_inst->value.id <= UINT32_MAX);
    x86_64_inst_t *inst = x86_64_asm_alloc(sizeof(*inst));
    inst->instruction = select_binary_opcode(ir_inst->opcode);
    inst->binary.result = (x86_64_vreg_t)ir_inst->value.id;
    inst->binary.lhs = select_value(ir_inst->binary.lhs);
    inst->binary.rhs = select_value(ir_inst->binary.rhs);
    static_array_push(label->instructions, inst);
}

static x86_64_function_t *select_function(ir_function_t *ir_function, x86_64_module_t *module)
{
    x86_64_function_t *function = x86_64_asm_alloc(sizeof(*function));
    memset(function, 0, sizeof(*function));
    function->module = module;
    function->name = ir_function->name;
    static_array_create(x86_64_label_t *, array_size(ir_function->blocks), function->labels);

    ir_block_t *ir_block;
    foreach (ir_function->blocks, ir_block)
    {
        x86_64_label_t *label = x86_64_asm_alloc(sizeof(*label));
        memset(label, 0, sizeof(*label));
        label->function = function;
        label->id = ir_block->id;
        static_array_create(x86_64_inst_t *, array_size(ir_block->instructions) + (ir_block->terminator ? 1 : 0),
                            label->instructions);

        ir_inst_t *ir_inst;
        foreach_nested(ir_block->instructions, ir_inst, 1)
        {
            switch (ir_inst->opcode)
            {
            case IR_ADD:
            case IR_SUB:
            case IR_MUL:
            case IR_DIV:
            case IR_REM:
                select_binary_instruction(ir_inst, label);
                break;
            case IR_RET:
            {
                x86_64_inst_t *inst = x86_64_asm_alloc(sizeof(x86_64_inst_t));
                inst->instruction = X86_64_INST_RET;
                inst->ret.value = select_value(ir_inst->ret.value);
                static_array_push(label->instructions, inst);

                break;
            }

            case IR_BR:
            case IR_COND_BR:
            case IR_LOAD:
            case IR_STORE:
            case IR_WRITE:
            case IR_ALLOCA:
            case IR_CMP_EQ:
            case IR_CMP_NE:
            case IR_CMP_LT:
            case IR_CMP_LE:
            case IR_CMP_GT:
            case IR_CMP_GE:
            case IR_CALL:
            case IR_PHI:
            default:
                ASSERT(0);
            }
        }

        if (ir_block->terminator)
        {
            switch (ir_block->terminator->opcode)
            {
            case IR_RET:
            {
                x86_64_inst_t *inst = x86_64_asm_alloc(sizeof(*inst));
                inst->instruction = X86_64_INST_RET;
                inst->ret.value =
                    ir_block->terminator->ret.value ? select_value(ir_block->terminator->ret.value) : NULL;
                static_array_push(label->instructions, inst);
                break;
            }
            case IR_BR:
            case IR_COND_BR:
            default:
                ASSERT(0);
            }
        }

        array_push(function->labels, label);
    }

    return function;
}

x86_64_module_t *select_instructions(ir_module_t *ir_module)
{
    ASSERT(ir_module);

    x86_64_module_t *module = x86_64_asm_alloc(sizeof(*module));
    memset(module, 0, sizeof(*module));
    static_array_create(x86_64_function_t *, array_size(ir_module->functions), module->functions);

    ir_function_t *ir_function;
    foreach (ir_module->functions, ir_function)
        array_push(module->functions, select_function(ir_function, module));

    return module;
}
