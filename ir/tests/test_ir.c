#include "testing.h"

#include "hlir/hlir.h"

static test_result_t ir_integer_constant_has_type_and_value(void)
{
    ir_constant_t *constant = ir_constant_create_integer(-42);
    TEST_ASSERT_EQ(IR_VALUE_CONSTANT, constant->base.kind);
    TEST_ASSERT_EQ(IR_TYPE_INTEGER, constant->base.type->kind);
    TEST_ASSERT_EQ(32, constant->base.type->integer.bits);
    TEST_ASSERT_EQ(-42, constant->value);
    TEST_SUCCESS();
}

static test_result_t ir_instruction_result_keeps_type_and_kind(void)
{
    ir_type_t type = {.kind = IR_TYPE_INTEGER, .integer = {.bits = 32}};
    ir_inst_t *instruction = ir_instruction_create(IR_ADD);
    ir_value_t *result = ir_instruction_set_result(instruction, &type);
    TEST_ASSERT_EQ(IR_VALUE_INSTRUCTION, result->kind);
    TEST_ASSERT_EQ(IR_TYPE_INTEGER, result->type->kind);
    TEST_ASSERT_EQ(32, result->type->integer.bits);
    TEST_ASSERT_EQ(IR_ADD, instruction->opcode);
    TEST_SUCCESS();
}

static test_result_t ir_block_insert_preserves_order(void)
{
    ir_block_t block = {0};
    array_create(ir_inst_t *, block.instructions);

    ir_inst_t first = {.opcode = IR_ADD};
    ir_inst_t second = {.opcode = IR_SUB};
    ir_inst_t middle = {.opcode = IR_MUL};
    ir_block_insert_instruction(&block, 0, &first);
    ir_block_insert_instruction(&block, 1, &second);
    ir_block_insert_instruction(&block, 1, &middle);
    TEST_ASSERT_EQ(3, array_size(block.instructions));
    TEST_ASSERT_EQ(&first, block.instructions[0]);
    TEST_ASSERT_EQ(&middle, block.instructions[1]);
    TEST_ASSERT_EQ(&second, block.instructions[2]);
    array_free(block.instructions);
    TEST_SUCCESS();
}

void register_ir_tests(void)
{
    TEST_REGISTER(ir_integer_constant_has_type_and_value);
    TEST_REGISTER(ir_instruction_result_keeps_type_and_kind);
    TEST_REGISTER(ir_block_insert_preserves_order);
}
