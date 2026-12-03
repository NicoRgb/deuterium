#include "hlir/hlir.h"

#include "external/arena.h"

#include <string.h>

static Arena ir_arena = {0};
static ir_value_id_t current_ir_id;

void *ir_alloc(size_t size)
{
    void *result = arena_alloc(&ir_arena, size);
    if (!result)
    {
        log_error("failed to allocate memory");
        exit(EXIT_FAILURE);
    }

    return result;
}

ir_value_id_t ir_generate_id(void)
{
    return current_ir_id++;
}

ir_allocation_mark_t ir_allocation_mark(void)
{
    Arena_Mark mark = arena_snapshot(&ir_arena);
    return (ir_allocation_mark_t){.region = mark.region, .count = mark.count, .next_value_id = current_ir_id};
}

void ir_allocation_rewind(ir_allocation_mark_t mark)
{
    Arena_Mark arena_mark = {.region = mark.region, .count = mark.count};
    arena_rewind(&ir_arena, arena_mark);
    current_ir_id = mark.next_value_id;
}

ir_constant_t *ir_constant_create_integer(int64_t value)
{
    ir_constant_t *constant = ir_alloc(sizeof(ir_constant_t));
    ir_type_t *type = ir_alloc(sizeof(ir_type_t));
    type->kind = IR_TYPE_INTEGER;
    type->integer.bits = 32;

    constant->base.kind = IR_VALUE_CONSTANT;
    constant->base.id = ir_generate_id();
    constant->base.type = type;
    constant->value = value;

    return constant;
}

ir_inst_t *ir_instruction_create(ir_opcode_t opcode)
{
    ir_inst_t *instruction = ir_alloc(sizeof(ir_inst_t));
    memset(instruction, 0, sizeof(*instruction));
    instruction->opcode = opcode;
    return instruction;
}

ir_value_t *ir_instruction_set_result(ir_inst_t *instruction, ir_type_t *type)
{
    ASSERT(instruction);
    ASSERT(type);

    instruction->value.id = ir_generate_id();
    instruction->value.kind = IR_VALUE_INSTRUCTION;
    instruction->value.type = type;
    return &instruction->value;
}

void ir_block_insert_instruction(ir_block_t *block, size_t insert_index, ir_inst_t *instruction)
{
    ASSERT(block);
    ASSERT(instruction);

    size_t old_size = array_size(block->instructions);
    ASSERT(insert_index <= old_size);

    array_push(block->instructions, (ir_inst_t *)NULL);
    for (size_t i = old_size; i > insert_index; --i)
        block->instructions[i] = block->instructions[i - 1];

    block->instructions[insert_index] = instruction;
}
