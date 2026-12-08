#include "array.h"
#include "bitmap.h"
#include "deuterium/targets/machine.h"

static void update_live_interval(x86_64_register_allocation_t *allocation, x86_64_vreg_t vreg, size_t index)
{
    for (size_t i = 0; i < array_size(allocation->intervals); ++i)
    {
        x86_64_live_interval_t *interval = &allocation->intervals[i];
        if (interval->vreg == vreg)
        {
            interval->end = index;
            return;
        }
    }

    x86_64_live_interval_t interval = {0};
    interval.start = index;
    interval.end = index;
    interval.vreg = vreg;
    array_push(allocation->intervals, interval);
}

static void collect_live_intervals(x86_64_register_allocation_t *allocation)
{
    size_t index = 0;

    x86_64_label_t *label;
    foreach (allocation->function->labels, label)
    {
        x86_64_inst_t *inst;
        foreach_nested(label->instructions, inst, 1)
        {
            index++;
            switch (inst->instruction)
            {
            case X86_64_INST_RET:
                if (inst->ret.value && inst->ret.value->kind == X86_64_VALUE_KIND_VREG)
                {
                    update_live_interval(allocation, inst->ret.value->vreg, index);
                    for (size_t i = 0; i < array_size(allocation->intervals); ++i)
                        if (allocation->intervals[i].vreg == inst->ret.value->vreg)
                            allocation->intervals[i].returned = true;
                }
                break;
            case X86_64_INST_MOV:
                if (inst->mov.destination.kind == X86_64_LOCATION_VREG)
                    update_live_interval(allocation, inst->mov.destination.value.vreg, index);
                if (inst->mov.value->kind == X86_64_VALUE_KIND_VREG)
                    update_live_interval(allocation, inst->mov.value->vreg, index);
                break;
            case X86_64_INST_ADD:
            case X86_64_INST_SUB:
            case X86_64_INST_MUL:
            case X86_64_INST_DIV:
            case X86_64_INST_REM:
                update_live_interval(allocation, inst->binary.result, index);

                if (inst->binary.lhs->kind == X86_64_VALUE_KIND_VREG)
                    update_live_interval(allocation, inst->binary.lhs->vreg, index);
                if (inst->binary.rhs->kind == X86_64_VALUE_KIND_VREG)
                    update_live_interval(allocation, inst->binary.rhs->vreg, index);
                break;
            default:
                ASSERT(0);
            }
        }
    }
}

static void sort_by_start(array_t(x86_64_live_interval_t) intervals)
{
    ASSERT(intervals);

    for (size_t i = 1; i < array_size(intervals); i++)
    {
        x86_64_live_interval_t current = intervals[i];
        size_t j = i;
        while (j > 0 && intervals[j - 1].start > current.start)
        {
            intervals[j] = intervals[j - 1];
            j--;
        }
        intervals[j] = current;
    }
}

static void sort_by_end(array_t(x86_64_live_interval_t) intervals)
{
    ASSERT(intervals);

    for (size_t i = 1; i < array_size(intervals); i++)
    {
        x86_64_live_interval_t current = intervals[i];
        size_t j = i;
        /* Active intervals must be ordered earliest-ending first for expiration. */
        while (j > 0 && intervals[j - 1].end > current.end)
        {
            intervals[j] = intervals[j - 1];
            j--;
        }
        intervals[j] = current;
    }
}

static bool function_uses_division(const x86_64_function_t *function)
{
    x86_64_label_t *label;
    foreach (function->labels, label)
    {
        x86_64_inst_t *inst;
        foreach_nested(label->instructions, inst, 1)
        {
            if (inst->instruction == X86_64_INST_DIV || inst->instruction == X86_64_INST_REM)
                return true;
        }
    }
    return false;
}

static x86_64_vreg_t binary_rhs_for_result(const x86_64_function_t *function, x86_64_vreg_t result)
{
    x86_64_label_t *label;
    foreach (function->labels, label)
    {
        x86_64_inst_t *inst;
        foreach_nested(label->instructions, inst, 1)
        {
            switch (inst->instruction)
            {
            case X86_64_INST_ADD:
            case X86_64_INST_SUB:
            case X86_64_INST_MUL:
            case X86_64_INST_DIV:
            case X86_64_INST_REM:
                if (inst->binary.result == result && inst->binary.rhs->kind == X86_64_VALUE_KIND_VREG)
                    return inst->binary.rhs->vreg;
                break;
            case X86_64_INST_RET:
            case X86_64_INST_MOV:
                break;
            default:
                ASSERT(0);
            }
        }
    }
    return X86_64_VREG_INVALID;
}

static void assign_locations(x86_64_register_allocation_t *allocation)
{
    size_t stack_slot_count = 0;
    sort_by_start(allocation->intervals); // maybe already sorted, but just to be sure

    array_t(x86_64_live_interval_t) active;
    array_create(x86_64_live_interval_t, active);
    bitmap_t free_registers;
    bitmap_init(&free_registers, X86_64_REG_COUNT, true);
    if (function_uses_division(allocation->function))
    {
        // Signed division uses RAX and RDX as implicit inputs and outputs.
        bitmap_clear(&free_registers, X86_64_REG_RAX);
        bitmap_clear(&free_registers, X86_64_REG_RDX);
    }

    for (size_t next = 0; next < array_size(allocation->intervals); ++next)
    {
        x86_64_live_interval_t *interval = &allocation->intervals[next];

        /* The second operand is the two-address destination, so the result can reuse its register. */
        x86_64_vreg_t tied_rhs = binary_rhs_for_result(allocation->function, interval->vreg);
        bool reused_rhs_register = false;
        if (tied_rhs != X86_64_VREG_INVALID)
        {
            for (size_t i = 0; i < array_size(allocation->intervals); ++i)
            {
                x86_64_live_interval_t *rhs = &allocation->intervals[i];
                if (rhs->vreg == tied_rhs && rhs->end == interval->start &&
                    rhs->location == X86_64_LOCATION_REGISTER)
                {
                    interval->location = X86_64_LOCATION_REGISTER;
                    interval->assigned.reg = rhs->assigned.reg;

                    /* Transfer active ownership: the result now occupies rhs's register. */
                    for (size_t active_index = 0; active_index < array_size(active); ++active_index)
                    {
                        if (active[active_index].vreg == tied_rhs)
                        {
                            active[active_index] = *interval;
                            sort_by_end(active);
                            reused_rhs_register = true;
                            break;
                        }
                    }
                    break;
                }
            }

            if (reused_rhs_register)
                continue;
        }

        size_t active_index = 0;
        while (active_index < array_size(active))
        {
            if (active[active_index].end >= interval->start)
                break;

            if (active[active_index].location == X86_64_LOCATION_REGISTER)
                bitmap_set(&free_registers, active[active_index].assigned.reg);

            for (size_t i = active_index + 1; i < array_size(active); ++i)
                active[i - 1] = active[i];
            _array_set_size(active, array_size(active) - 1);
        }

        size_t reg = allocation->intervals[next].returned &&
                             bitmap_get(&free_registers, X86_64_SYSV_ABI.integer_return_register)
                         ? X86_64_SYSV_ABI.integer_return_register
                         : bitmap_find_set(&free_registers);
        if (reg < X86_64_REG_COUNT)
        {
            interval->location = X86_64_LOCATION_REGISTER;
            interval->assigned.reg = (x86_64_reg_t)reg;
            bitmap_clear(&free_registers, reg);
            array_push(active, *interval);
            sort_by_end(active);
        }
        else
        {
            interval->location = X86_64_LOCATION_STACK;
            interval->assigned.stack_slot = stack_slot_count++;
        }
    }

    bitmap_free(&free_registers);
    array_free(active);

    allocation->stack_slot_count = stack_slot_count;
}

/* Find the allocation record for a virtual register. */
const x86_64_live_interval_t *x86_64_find_interval(const x86_64_register_allocation_t *allocation, x86_64_vreg_t vreg)
{
    for (size_t i = 0; i < array_size(allocation->intervals); ++i)
        if (allocation->intervals[i].vreg == vreg)
            return &allocation->intervals[i];
    return NULL;
}

static void insert_two_address_moves(x86_64_register_allocation_t *allocation)
{
    x86_64_label_t *label;
    foreach (allocation->function->labels, label)
    {
        size_t original_count = static_array_size(label->instructions);
        size_t move_count = 0;
        for (size_t i = 0; i < original_count; ++i)
        {
            x86_64_inst_t *inst = label->instructions[i];
            switch (inst->instruction)
            {
            case X86_64_INST_ADD:
            case X86_64_INST_SUB:
            case X86_64_INST_MUL:
            case X86_64_INST_DIV:
            case X86_64_INST_REM:
                if (inst->binary.rhs->kind == X86_64_VALUE_KIND_CONSTANT)
                    ++move_count;
                else if (inst->binary.rhs->kind == X86_64_VALUE_KIND_VREG)
                {
                    const x86_64_live_interval_t *rhs = x86_64_find_interval(allocation, inst->binary.rhs->vreg);
                    const x86_64_live_interval_t *result = x86_64_find_interval(allocation, inst->binary.result);
                    ASSERT(rhs && result);
                    if (rhs->location != result->location ||
                        (rhs->location == X86_64_LOCATION_REGISTER && rhs->assigned.reg != result->assigned.reg) ||
                        (rhs->location == X86_64_LOCATION_STACK &&
                         rhs->assigned.stack_slot != result->assigned.stack_slot))
                        move_count++;
                }
                else
                    ASSERT(0);
                break;
            case X86_64_INST_RET:
            case X86_64_INST_MOV:
                break;
            default:
                ASSERT(0);
            }
        }

        if (!move_count)
            continue;

        static_array_t(x86_64_inst_t *) rewritten;
        static_array_create(x86_64_inst_t *, original_count + move_count, rewritten);
        for (size_t i = 0; i < original_count; ++i)
        {
            x86_64_inst_t *inst = label->instructions[i];
            switch (inst->instruction)
            {
            case X86_64_INST_ADD:
            case X86_64_INST_SUB:
            case X86_64_INST_MUL:
            case X86_64_INST_DIV:
            case X86_64_INST_REM:
                if (inst->binary.rhs->kind == X86_64_VALUE_KIND_CONSTANT)
                {
                    x86_64_inst_t *move = x86_64_asm_alloc(sizeof(*move));
                    move->instruction = X86_64_INST_MOV;
                    move->mov.destination.kind = X86_64_LOCATION_VREG;
                    move->mov.destination.value.vreg = inst->binary.result;
                    move->mov.value = inst->binary.rhs;
                    static_array_push(rewritten, move);

                    x86_64_value_t *result_value = x86_64_asm_alloc(sizeof(*result_value));
                    result_value->kind = X86_64_VALUE_KIND_VREG;
                    result_value->vreg = inst->binary.result;
                    inst->binary.rhs = result_value;
                }
                else if (inst->binary.rhs->kind == X86_64_VALUE_KIND_VREG)
                {
                    const x86_64_live_interval_t *rhs = x86_64_find_interval(allocation, inst->binary.rhs->vreg);
                    const x86_64_live_interval_t *result = x86_64_find_interval(allocation, inst->binary.result);
                    bool same = rhs->location == result->location &&
                                (rhs->location == X86_64_LOCATION_REGISTER
                                     ? rhs->assigned.reg == result->assigned.reg
                                     : rhs->assigned.stack_slot == result->assigned.stack_slot);
                    if (!same)
                    {
                        x86_64_inst_t *move = x86_64_asm_alloc(sizeof(*move));
                        move->instruction = X86_64_INST_MOV;
                        move->mov.destination.kind = X86_64_LOCATION_VREG;
                        move->mov.destination.value.vreg = inst->binary.result;
                        move->mov.value = inst->binary.rhs;
                        static_array_push(rewritten, move);
                        x86_64_value_t *result_value = x86_64_asm_alloc(sizeof(*result_value));
                        result_value->kind = X86_64_VALUE_KIND_VREG;
                        result_value->vreg = inst->binary.result;
                        inst->binary.rhs = result_value;
                    }
                }
                else
                    ASSERT(0);
                break;
            case X86_64_INST_RET:
            case X86_64_INST_MOV:
                break;
            default:
                ASSERT(0);
            }
            static_array_push(rewritten, inst);
        }
        static_array_free(label->instructions);
        label->instructions = rewritten;
    }
}

x86_64_register_allocation_t *x86_64_allocate_registers(x86_64_function_t *function)
{
    x86_64_register_allocation_t *allocation = x86_64_asm_alloc(sizeof(x86_64_register_allocation_t));
    allocation->function = function;
    array_create(x86_64_live_interval_t, allocation->intervals);

    collect_live_intervals(allocation); // TODO: not correct for some control flows
    assign_locations(allocation);
    insert_two_address_moves(allocation);

    return allocation;
}
