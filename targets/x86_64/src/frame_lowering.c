#include "deuterium/targets/machine.h"

#define X86_64_STACK_SLOT_SIZE 8
#define X86_64_STACK_ALIGNMENT 16

static void lower_return_values(x86_64_register_allocation_t *allocation)
{
    x86_64_label_t *label;
    foreach (allocation->function->labels, label)
    {
        size_t count = static_array_size(label->instructions);
        size_t moves = 0;
        for (size_t i = 0; i < count; i++)
        {
            x86_64_inst_t *inst = label->instructions[i];
            if (inst->instruction != X86_64_INST_RET || !inst->ret.value)
                continue;

            bool needs_move = inst->ret.value->kind == X86_64_VALUE_KIND_CONSTANT;
            if (inst->ret.value->kind == X86_64_VALUE_KIND_VREG)
            {
                const x86_64_live_interval_t *interval = x86_64_find_interval(allocation, inst->ret.value->vreg);
                ASSERT(interval);
                needs_move = interval->location != X86_64_LOCATION_REGISTER ||
                             interval->assigned.reg != X86_64_SYSV_ABI.integer_return_register;
            }
            if (needs_move)
                moves++;
        }

        if (!moves)
            continue;

        static_array_t(x86_64_inst_t *) rewritten;
        static_array_create(x86_64_inst_t *, count + moves, rewritten);
        for (size_t i = 0; i < count; i++)
        {
            x86_64_inst_t *inst = label->instructions[i];
            if (inst->instruction == X86_64_INST_RET && inst->ret.value)
            {
                bool needs_move = inst->ret.value->kind == X86_64_VALUE_KIND_CONSTANT;
                if (inst->ret.value->kind == X86_64_VALUE_KIND_VREG)
                {
                    const x86_64_live_interval_t *interval = x86_64_find_interval(allocation, inst->ret.value->vreg);
                    needs_move = interval->location != X86_64_LOCATION_REGISTER ||
                                 interval->assigned.reg != X86_64_SYSV_ABI.integer_return_register;
                }
                if (needs_move)
                {
                    x86_64_inst_t *move = x86_64_asm_alloc(sizeof(*move));
                    move->instruction = X86_64_INST_MOV;
                    move->mov.destination.kind = X86_64_MACHINE_LOCATION_REGISTER;
                    move->mov.destination.value.reg = X86_64_SYSV_ABI.integer_return_register;
                    move->mov.value = inst->ret.value;
                    static_array_push(rewritten, move);
                }
            }
            static_array_push(rewritten, inst);
        }
        static_array_free(label->instructions);
        label->instructions = rewritten;
    }
}

void x86_64_lower_frame(x86_64_register_allocation_t *allocation)
{
    ASSERT(allocation);
    ASSERT(allocation->function);
    lower_return_values(allocation);

    for (size_t i = 0; i < array_size(allocation->intervals); ++i)
    {
        x86_64_live_interval_t *interval = &allocation->intervals[i];
        if (interval->location != X86_64_LOCATION_STACK)
            continue;

        ASSERT(interval->assigned.stack_slot < allocation->stack_slot_count);
        interval->stack_offset = -(ptrdiff_t)((interval->assigned.stack_slot + 1) * X86_64_STACK_SLOT_SIZE);
    }

    size_t frame_size = allocation->stack_slot_count * X86_64_STACK_SLOT_SIZE;
    size_t remainder = frame_size % X86_64_STACK_ALIGNMENT;
    if (remainder)
        frame_size += X86_64_STACK_ALIGNMENT - remainder;

    allocation->function->frame_size = frame_size;
}
