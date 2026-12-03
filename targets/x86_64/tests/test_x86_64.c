#include "testing.h"
#include "deuterium/targets/machine.h"

static test_result_t selection_lowers_constant_return(void)
{
    ir_module_t ir = {0};
    ir_function_t function = {.name = "main"};
    ir_block_t block = {.id = 3};
    ir_type_t int_type = {.kind = IR_TYPE_INTEGER, .integer = {.bits = 32}};
    ir_constant_t constant = {.base = {.id = 1, .kind = IR_VALUE_CONSTANT, .type = &int_type}, .value = 42};
    ir_inst_t ret = {.opcode = IR_RET, .ret.value = &constant.base};
    block.terminator = &ret;
    array_create(ir_inst_t *, block.instructions);
    array_create(ir_block_t *, function.blocks);
    array_push(function.blocks, &block);
    array_create(ir_function_t *, ir.functions);
    array_push(ir.functions, &function);

    x86_64_module_t *machine = select_instructions(&ir);
    TEST_ASSERT_EQ(1, static_array_size(machine->functions));
    x86_64_label_t *label = machine->functions[0]->labels[0];
    TEST_ASSERT_EQ(1, static_array_size(label->instructions));
    TEST_ASSERT_EQ(X86_64_INST_RET, label->instructions[0]->instruction);
    TEST_ASSERT_EQ(42, label->instructions[0]->ret.value->constant);
    arena_reset(&x86_64_asm_arena);
    array_free(block.instructions);
    array_free(function.blocks);
    array_free(ir.functions);
    TEST_SUCCESS();
}

static test_result_t allocation_prefers_rax_for_returned_vreg(void)
{
    x86_64_function_t function = {.name = "f"};
    x86_64_label_t label = {0};
    x86_64_inst_t ret = {.instruction = X86_64_INST_RET};
    x86_64_value_t value = {.kind = X86_64_VALUE_KIND_VREG, .vreg = 9};
    ret.ret.value = &value;
    static_array_create(x86_64_inst_t *, 1, label.instructions);
    static_array_push(label.instructions, &ret);
    static_array_create(x86_64_label_t *, 1, function.labels);
    static_array_push(function.labels, &label);

    x86_64_register_allocation_t *allocation = x86_64_allocate_registers(&function);
    const x86_64_live_interval_t *interval = x86_64_find_interval(allocation, 9);
    TEST_ASSERT(interval != NULL);
    TEST_ASSERT_EQ(X86_64_LOCATION_REGISTER, interval->location);
    TEST_ASSERT_EQ(X86_64_SYSV_ABI.integer_return_register, interval->assigned.reg);
    arena_reset(&x86_64_asm_arena);
    TEST_SUCCESS();
}

static test_result_t frame_lowering_adds_return_move_and_aligns_frame(void)
{
    x86_64_function_t function = {.name = "f"};
    x86_64_label_t label = {0};
    x86_64_value_t value = {.kind = X86_64_VALUE_KIND_CONSTANT, .constant = 5};
    x86_64_inst_t ret = {.instruction = X86_64_INST_RET, .ret.value = &value};
    static_array_create(x86_64_inst_t *, 1, label.instructions);
    static_array_push(label.instructions, &ret);
    static_array_create(x86_64_label_t *, 1, function.labels);
    static_array_push(function.labels, &label);
    x86_64_register_allocation_t allocation = {.function = &function, .stack_slot_count = 1};
    array_create(x86_64_live_interval_t, allocation.intervals);

    x86_64_lower_frame(&allocation);
    TEST_ASSERT_EQ(2, static_array_size(label.instructions));
    TEST_ASSERT_EQ(X86_64_INST_MOV, label.instructions[0]->instruction);
    TEST_ASSERT_EQ(X86_64_MACHINE_LOCATION_REGISTER, label.instructions[0]->mov.destination.kind);
    TEST_ASSERT_EQ(X86_64_SYSV_ABI.integer_return_register, label.instructions[0]->mov.destination.value.reg);
    TEST_ASSERT_EQ(16, function.frame_size);
    array_free(allocation.intervals);
    arena_reset(&x86_64_asm_arena);
    TEST_SUCCESS();
}

void register_x86_64_tests(void)
{
    TEST_REGISTER(selection_lowers_constant_return);
    TEST_REGISTER(allocation_prefers_rax_for_returned_vreg);
    TEST_REGISTER(frame_lowering_adds_return_move_and_aligns_frame);
}
