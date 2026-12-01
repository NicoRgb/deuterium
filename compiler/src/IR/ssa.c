#include "array.h"
#include "hlir.h"
#include "logger.h"

typedef struct
{
    ir_value_t *local;
    ir_value_t *current_value;
} ssa_binding_t;

typedef array_t(ssa_binding_t) ssa_state_t;

typedef struct
{
    ir_block_t *block;
    array_t(ir_block_t *) predecessors;
    size_t remaining_predecessors;
    ssa_state_t out_state;
} ssa_block_info_t;

typedef struct
{
    ir_inst_t *instruction;
    ir_value_t *local;
} ssa_pending_phi_t;

typedef array_t(ssa_pending_phi_t) ssa_phi_list_t;

static ir_value_t *current_value_for(ssa_state_t state, ir_value_t *value)
{
    ASSERT(value);

    switch (value->kind)
    {
    case IR_VALUE_LOCAL:
    case IR_VALUE_PARAMETER:
    {
        ssa_binding_t binding;
        foreach (state, binding)
        {
            if (binding.local == value)
                return binding.current_value;
        }
        return value;
    }

    case IR_VALUE_CONSTANT:
    case IR_VALUE_GLOBAL:
    case IR_VALUE_FUNCTION:
    case IR_VALUE_INSTRUCTION:
        return value;

    default:
        ASSERT(0);
        return NULL;
    }
}

static void set_current_value(ssa_state_t *state, ir_value_t *local, ir_value_t *value)
{
    ASSERT(state);
    ASSERT(local);
    ASSERT(value);

    switch (local->kind)
    {
    case IR_VALUE_LOCAL:
    case IR_VALUE_PARAMETER:
        break;

    case IR_VALUE_CONSTANT:
    case IR_VALUE_GLOBAL:
    case IR_VALUE_FUNCTION:
    case IR_VALUE_INSTRUCTION:
    default:
        ASSERT(0);
    }

    for (size_t i = 0; i < array_size(*state); ++i)
    {
        if ((*state)[i].local == local)
        {
            (*state)[i].current_value = value;
            return;
        }
    }

    ssa_binding_t binding = {local, value};
    array_push((*state), binding);
}

static void rewrite_value(ssa_state_t state, ir_value_t **value)
{
    ASSERT(value);
    if (*value)
        *value = current_value_for(state, *value);
}

static void rewrite_instruction_uses(ir_inst_t *instruction, ssa_state_t state)
{
    ASSERT(instruction);

    switch (instruction->opcode)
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
        rewrite_value(state, &instruction->binary.lhs);
        rewrite_value(state, &instruction->binary.rhs);
        break;

    case IR_LOAD:
        rewrite_value(state, &instruction->load.address);
        break;

    case IR_STORE:
        rewrite_value(state, &instruction->store.address);
        rewrite_value(state, &instruction->store.value);
        break;

    case IR_WRITE:
        ASSERT(0); // Writes are handled separately so they can be removed.
        break;

    case IR_ALLOCA:
    case IR_BR:
        break;

    case IR_COND_BR:
        rewrite_value(state, &instruction->cond_br.condition);
        break;

    case IR_CALL:
        rewrite_value(state, &instruction->call.callee);
        for (size_t i = 0; i < array_size(instruction->call.arguments); ++i)
            rewrite_value(state, &instruction->call.arguments[i]);
        break;

    case IR_RET:
        rewrite_value(state, &instruction->ret.value);
        break;

    case IR_PHI:
        // Phi inputs are already tied to predecessor edges
        break;

    default:
        ASSERT(0);
    }
}

static ssa_block_info_t *find_block_info(array_t(ssa_block_info_t *) infos, ir_block_t *block)
{
    ssa_block_info_t *info;
    foreach (infos, info)
    {
        if (info->block == block)
            return info;
    }
    return NULL;
}

static void add_predecessor(ssa_block_info_t *successor, ir_block_t *predecessor)
{
    ASSERT(successor);
    ASSERT(predecessor);

    ir_block_t *existing;
    foreach (successor->predecessors, existing)
    {
        if (existing == predecessor)
            return;
    }
    array_push(successor->predecessors, predecessor);
}

static void build_predecessors(array_t(ssa_block_info_t *) infos)
{
    ssa_block_info_t *source;
    foreach (infos, source)
    {
        ASSERT(source->block->terminator);
        ir_inst_t *terminator = source->block->terminator;

        switch (terminator->opcode)
        {
        case IR_BR:
        {
            ssa_block_info_t *target = find_block_info(infos, terminator->br.target);
            ASSERT(target);
            add_predecessor(target, source->block);
            break;
        }

        case IR_COND_BR:
        {
            ssa_block_info_t *true_target = find_block_info(infos, terminator->cond_br.true_block);
            ssa_block_info_t *false_target = find_block_info(infos, terminator->cond_br.false_block);
            ASSERT(true_target);
            ASSERT(false_target);
            add_predecessor(true_target, source->block);
            add_predecessor(false_target, source->block);
            break;
        }

        case IR_RET:
            break;

        default:
            ASSERT(0);
        }
    }
}

static void topological_order(array_t(ssa_block_info_t *) infos, array_t(ssa_block_info_t *) * order)
{
    array_t(ssa_block_info_t *) ready;
    array_create(ssa_block_info_t *, ready);
    array_create(ssa_block_info_t *, *order);

    ssa_block_info_t *info;
    foreach (infos, info)
    {
        info->remaining_predecessors = 0;
        for (size_t predecessor_index = 0; predecessor_index < array_size(info->predecessors);
             predecessor_index++)
        {
            if (info->predecessors[predecessor_index] != info->block)
                info->remaining_predecessors++;
        }
        if (info->remaining_predecessors == 0)
            array_push(ready, info);
    }

    for (size_t head = 0; head < array_size(ready); head++)
    {
        ssa_block_info_t *next = ready[head];
        array_push((*order), next);

        for (size_t candidate_index = 0; candidate_index < array_size(infos); candidate_index++)
        {
            ssa_block_info_t *candidate = infos[candidate_index];
            for (size_t predecessor_index = 0; predecessor_index < array_size(candidate->predecessors);
                 predecessor_index++)
            {
                ir_block_t *predecessor = candidate->predecessors[predecessor_index];
                if (predecessor == candidate->block)
                    continue;

                if (predecessor == next->block)
                {
                    ASSERT(candidate->remaining_predecessors > 0);
                    candidate->remaining_predecessors--;
                    if (candidate->remaining_predecessors == 0)
                        array_push(ready, candidate);
                }
            }
        }
    }

    array_free(ready);
    ASSERT(array_size(*order) == array_size(infos));
}

static bool contains_local(array_t(ir_value_t *) locals, ir_value_t *local)
{
    ir_value_t *candidate;
    foreach (locals, candidate)
    {
        if (candidate == local)
            return true;
    }
    return false;
}

static bool is_cyclic_block(ssa_block_info_t *info)
{
    ASSERT(info);

    if (array_size(info->predecessors) == 0)
        return false;

    for (size_t predecessor_index = 0; predecessor_index < array_size(info->predecessors); ++predecessor_index)
    {
        ir_block_t *predecessor = info->predecessors[predecessor_index];
        if (predecessor == info->block)
        {
            return true;
        }
    }

    return false;
}

static void merge_predecessors(array_t(ssa_block_info_t *) infos, ssa_block_info_t *info, ssa_state_t *state,
                               ssa_phi_list_t *phis)
{
    ASSERT(infos);
    ASSERT(info);
    ASSERT(state);
    ASSERT(phis);

    array_create(ssa_binding_t, *state);
    array_create(ssa_pending_phi_t, *phis);

    if (array_size(info->predecessors) == 0)
        return;

    array_t(ir_value_t *) locals;
    array_create(ir_value_t *, locals);

    for (size_t predecessor_index = 0; predecessor_index < array_size(info->predecessors); ++predecessor_index)
    {
        ir_block_t *predecessor = info->predecessors[predecessor_index];
        if (predecessor == info->block)
        {
            continue;
        }

        ssa_block_info_t *pred_info = find_block_info(infos, predecessor);
        ASSERT(pred_info);

        for (size_t binding_index = 0; binding_index < array_size(pred_info->out_state); binding_index++)
        {
            ssa_binding_t binding = pred_info->out_state[binding_index];
            if (!contains_local(locals, binding.local))
                array_push(locals, binding.local);
        }
    }

    for (size_t local_index = 0; local_index < array_size(locals); local_index++)
    {
        ir_value_t *local = locals[local_index];

        if (is_cyclic_block(info))
        {
            ir_inst_t *phi = ir_instruction_create(IR_PHI);
            ir_instruction_set_result(phi, local->type);
            static_array_create(ir_incoming_t *, array_size(info->predecessors), phi->phi.incomings);

            for (size_t predecessor_index = 0; predecessor_index < array_size(info->predecessors);
                 predecessor_index++)
            {
                ir_block_t *predecessor = info->predecessors[predecessor_index];
                ir_incoming_t *incoming = ir_alloc(sizeof(*incoming));
                incoming->predecessor = predecessor;
                incoming->value = NULL;

                if (predecessor != info->block)
                {
                    ssa_block_info_t *pred_info = find_block_info(infos, predecessor);
                    ASSERT(pred_info);
                    incoming->value = current_value_for(pred_info->out_state, local);
                }

                static_array_push(phi->phi.incomings, incoming);
            }

            set_current_value(state, local, &phi->value);
            ssa_pending_phi_t pending = {phi, local};
            array_push((*phis), pending);
            continue;
        }

        ir_value_t *first_value = NULL;
        bool values_differ = false;

        for (size_t predecessor_index = 0; predecessor_index < array_size(info->predecessors); predecessor_index++)
        {
            ir_block_t *predecessor = info->predecessors[predecessor_index];
            ssa_block_info_t *pred_info = find_block_info(infos, predecessor);
            ASSERT(pred_info);
            ir_value_t *incoming_value = current_value_for(pred_info->out_state, local);

            if (!first_value)
                first_value = incoming_value;
            else if (first_value != incoming_value)
                values_differ = true;
        }

        ASSERT(first_value);
        if (!values_differ)
        {
            set_current_value(state, local, first_value);
            continue;
        }

        ir_inst_t *phi = ir_instruction_create(IR_PHI);
        ir_instruction_set_result(phi, local->type);
        static_array_create(ir_incoming_t *, array_size(info->predecessors), phi->phi.incomings);

        for (size_t predecessor_index = 0; predecessor_index < array_size(info->predecessors); predecessor_index++)
        {
            ir_block_t *predecessor = info->predecessors[predecessor_index];
            ssa_block_info_t *pred_info = find_block_info(infos, predecessor);
            ASSERT(pred_info);

            ir_incoming_t *incoming = ir_alloc(sizeof(*incoming));
            incoming->predecessor = predecessor;
            incoming->value = current_value_for(pred_info->out_state, local);
            static_array_push(phi->phi.incomings, incoming);
        }

        set_current_value(state, local, &phi->value);
        ssa_pending_phi_t pending = {phi, local};
        array_push((*phis), pending);
    }

    array_free(locals);
}

static void lower_block(array_t(ssa_block_info_t *) infos, ssa_block_info_t *info)
{
    ASSERT(info);

    ssa_state_t state;
    ssa_phi_list_t phis;
    merge_predecessors(infos, info, &state, &phis);

    array_t(ir_inst_t *) old_instructions = info->block->instructions;
    array_t(ir_inst_t *) lowered_instructions;
    array_create(ir_inst_t *, lowered_instructions);

    for (size_t i = 0; i < array_size(old_instructions); i++)
    {
        ir_inst_t *instruction = old_instructions[i];
        if (instruction->opcode == IR_WRITE)
        {
            rewrite_value(state, &instruction->write.value);
            set_current_value(&state, instruction->write.target, instruction->write.value);
            continue;
        }

        rewrite_instruction_uses(instruction, state);
        array_push(lowered_instructions, instruction);
    }

    if (info->block->terminator)
        rewrite_instruction_uses(info->block->terminator, state);

    array_free(old_instructions);
    info->block->instructions = lowered_instructions;

    info->out_state = state;

    for (size_t phi_index = 0; phi_index < array_size(phis); phi_index++)
    {
        ssa_pending_phi_t *pending = &phis[phi_index];
        for (size_t incoming_index = 0;
             incoming_index < array_size(pending->instruction->phi.incomings); incoming_index++)
        {
            ir_incoming_t *incoming = pending->instruction->phi.incomings[incoming_index];
            if (incoming->predecessor == info->block)
                incoming->value = current_value_for(info->out_state, pending->local);
        }
    }

    for (size_t i = 0; i < array_size(phis); i++)
        ir_block_insert_instruction(info->block, i, phis[i].instruction);

    array_free(phis);
}

static void lower_function(ir_function_t *function)
{
    ASSERT(function);

    array_t(ssa_block_info_t *) infos;
    array_create(ssa_block_info_t *, infos);

    ir_block_t *block;
    foreach (function->blocks, block)
    {
        ssa_block_info_t *info = ir_alloc(sizeof(*info));
        info->block = block;
        array_create(ir_block_t *, info->predecessors);
        info->out_state = NULL_ARRAY;
        array_push(infos, info);
    }

    build_predecessors(infos);

    array_t(ssa_block_info_t *) order;
    topological_order(infos, &order);

    ssa_block_info_t *info;
    foreach (order, info)
        lower_block(infos, info);

    foreach (infos, info)
    {
        array_free(info->predecessors);
        if (info->out_state)
            array_free(info->out_state);
    }
    array_free(order);
    array_free(infos);
}

void ssa_pass(ir_module_t *module)
{
    ASSERT(module);

    ir_function_t *function;
    foreach (module->functions, function)
        lower_function(function);
}
