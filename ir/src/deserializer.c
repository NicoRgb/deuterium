#include "array.h"
#include "serialization.h"
#include "hlir/hlir.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define READ_OR_FAIL(operation)                                                                                        \
    do                                                                                                                 \
    {                                                                                                                  \
        if ((operation) != 0)                                                                                          \
            return 1;                                                                                                  \
    } while (0)

#define MAX_DECODED_ITEMS 10000000ULL
#define MAX_DECODED_NAME_LENGTH 16777216ULL

typedef struct
{
    ir_value_id_t id;
    ir_value_kind_t kind;
    ir_value_t *value;
} value_entry_t;

typedef struct
{
    ir_block_id_t id;
    ir_block_t *block;
} block_entry_t;

typedef struct
{
    ir_value_t **slot;
    ir_value_id_t id;
    ir_value_kind_t kind;
} value_fixup_t;

typedef struct
{
    ir_block_t **slot;
    ir_block_id_t id;
} block_fixup_t;

typedef struct
{
    array_t(value_entry_t) values;
    array_t(block_entry_t) blocks;
    array_t(value_fixup_t) value_fixups;
    array_t(block_fixup_t) block_fixups;
} deserialize_context_t;

static int read_bytes(FILE *stream, void *data, size_t size)
{
    return !stream || (size != 0 && fread(data, 1, size, stream) != size);
}

static int read_u8(FILE *stream, uint8_t *value)
{
    return read_bytes(stream, value, sizeof(*value));
}

static int read_u32(FILE *stream, uint32_t *value)
{
    return read_bytes(stream, value, sizeof(*value));
}

static int read_u64(FILE *stream, uint64_t *value)
{
    return read_bytes(stream, value, sizeof(*value));
}

static int read_i64(FILE *stream, int64_t *value)
{
    return read_bytes(stream, value, sizeof(*value));
}

static int read_bool(FILE *stream, bool *value)
{
    uint8_t encoded;
    if (read_u8(stream, &encoded) || encoded > 1)
        return 1;

    *value = encoded != 0;
    return 0;
}

static int read_count(FILE *stream, size_t *count)
{
    uint64_t encoded;
    if (read_u64(stream, &encoded) || encoded > SIZE_MAX || encoded > MAX_DECODED_ITEMS)
        return 1;

    *count = (size_t)encoded;
    return 0;
}

static void free_type(ir_type_t *type)
{
    if (!type)
        return;

    switch (type->kind)
    {
    case IR_TYPE_VOID:
    case IR_TYPE_INTEGER:
        break;
    case IR_TYPE_ARRAY:
        free_type(type->array.element);
        break;
    case IR_TYPE_POINTER:
        free_type(type->pointer.dest);
        break;
    case IR_TYPE_FUNCTION:
        free_type(type->function.return_type);
        if (type->function.parameter_types)
        {
            for (size_t i = 0; i < array_size(type->function.parameter_types); i++)
                free_type(type->function.parameter_types[i]);
            array_free(type->function.parameter_types);
        }
        break;
    default:
        break;
    }
}

static ir_value_t *find_value(const deserialize_context_t *context, ir_value_id_t id)
{
    for (size_t i = 0; i < array_size(context->values); i++)
        if (context->values[i].id == id)
            return context->values[i].value;
    return NULL;
}

static ir_value_kind_t find_value_kind(const deserialize_context_t *context, ir_value_id_t id, bool *found)
{
    for (size_t i = 0; i < array_size(context->values); i++)
    {
        if (context->values[i].id == id)
        {
            *found = true;
            return context->values[i].kind;
        }
    }
    *found = false;
    return IR_VALUE_CONSTANT;
}

static int register_value(deserialize_context_t *context, ir_value_t *value)
{
    if (!value)
        return 1;

    for (size_t i = 0; i < array_size(context->values); i++)
    {
        if (context->values[i].id == value->id)
            return 1;
    }

    array_push(context->values, ((value_entry_t){.id = value->id, .kind = value->kind, .value = value}));
    return 0;
}

static int register_block(deserialize_context_t *context, ir_block_t *block)
{
    for (size_t i = 0; i < array_size(context->blocks); i++)
        if (context->blocks[i].id == block->id)
            return 1;

    array_push(context->blocks, ((block_entry_t){.id = block->id, .block = block}));
    return 0;
}

static ir_block_t *find_block(const deserialize_context_t *context, ir_block_id_t id)
{
    for (size_t i = 0; i < array_size(context->blocks); i++)
        if (context->blocks[i].id == id)
            return context->blocks[i].block;
    return NULL;
}

static int deserialize_type(FILE *stream, ir_type_t **out_type)
{
    uint8_t encoded_kind;
    if (read_u8(stream, &encoded_kind))
        return 1;
    if (encoded_kind > IR_TYPE_FUNCTION)
        return 1;

    ir_type_t *type = ir_alloc(sizeof(*type));
    memset(type, 0, sizeof(*type));
    type->kind = (ir_type_kind_t)encoded_kind;

    switch (type->kind)
    {
    case IR_TYPE_VOID:
        break;
    case IR_TYPE_INTEGER:
        if (read_u32(stream, &type->integer.bits))
            goto fail;
        if (type->integer.bits == 0)
            goto fail;
        break;
    case IR_TYPE_ARRAY:
    {
        uint64_t size;
        if (read_u64(stream, &size))
            goto fail;
        if (size > SIZE_MAX)
            goto fail;
        type->array.size = (size_t)size;
        if (deserialize_type(stream, &type->array.element))
            goto fail;
        break;
    }
    case IR_TYPE_POINTER:
        if (deserialize_type(stream, &type->pointer.dest))
            goto fail;
        break;
    case IR_TYPE_FUNCTION:
    {
        if (deserialize_type(stream, &type->function.return_type))
            goto fail;

        size_t parameter_count;
        if (read_count(stream, &parameter_count))
            goto fail;
        array_create(ir_type_t *, type->function.parameter_types);
        for (size_t i = 0; i < parameter_count; i++)
        {
            ir_type_t *parameter_type = NULL;
            if (deserialize_type(stream, &parameter_type))
                goto fail;
            array_push(type->function.parameter_types, parameter_type);
        }
        break;
    }
    default:
        goto fail;
    }

    *out_type = type;
    return 0;

fail:
    free_type(type);
    return 1;
}

static int deserialize_value_record(FILE *stream, deserialize_context_t *context, bool has_presence,
                                    bool is_definition, ir_value_t **out_value)
{
    bool present = true;
    if (has_presence && read_bool(stream, &present))
        return 1;
    if (!present)
    {
        *out_value = NULL;
        return is_definition ? 1 : 0;
    }

    uint64_t id;
    uint32_t encoded_kind;
    bool has_type;
    READ_OR_FAIL(read_u64(stream, &id));
    READ_OR_FAIL(read_u32(stream, &encoded_kind));
    if (encoded_kind > IR_VALUE_LOCAL)
        return 1;
    READ_OR_FAIL(read_bool(stream, &has_type));

    ir_type_t *type = NULL;
    if (has_type && deserialize_type(stream, &type))
        return 1;

    ir_value_kind_t kind = (ir_value_kind_t)encoded_kind;
    if (is_definition && kind != IR_VALUE_INSTRUCTION)
    {
        free_type(type);
        return 1;
    }
    if (kind == IR_VALUE_CONSTANT)
    {
        int64_t literal;
        if (!type || read_i64(stream, &literal))
        {
            free_type(type);
            return 1;
        }

        ir_value_t *existing = find_value(context, id);
        if (existing)
        {
            bool found;
            ir_value_kind_t existing_kind = find_value_kind(context, id, &found);
            free_type(type);
            if (!found || existing_kind != kind || ((ir_constant_t *)existing)->value != literal)
                return 1;
            *out_value = existing;
            return 0;
        }

        ir_constant_t *constant = ir_alloc(sizeof(*constant));
        constant->base.id = id;
        constant->base.kind = kind;
        constant->base.type = type;
        constant->value = literal;
        if (register_value(context, &constant->base))
            return 1;
        *out_value = &constant->base;
        return 0;
    }

    if (is_definition)
    {
        if (!type)
            return 1;
        ir_value_t *value = *out_value;
        if (!value)
            return 1;
        value->id = id;
        value->kind = kind;
        value->type = type;
        if (register_value(context, value))
        {
            free_type(type);
            return 1;
        }
        return 0;
    }

    if (kind == IR_VALUE_LOCAL)
    {
        if (!type)
            return 1;
        ir_local_t *local = ir_alloc(sizeof(*local));
        local->value.id = id;
        local->value.kind = kind;
        local->value.type = type;
        ir_value_t *existing = find_value(context, id);
        if (existing)
        {
            bool found;
            ir_value_kind_t existing_kind = find_value_kind(context, id, &found);
            free_type(type);
            if (!found || existing_kind != kind)
                return 1;
            *out_value = existing;
            return 0;
        }
        if (register_value(context, &local->value))
            return 1;
        *out_value = &local->value;
        return 0;
    }

    free_type(type);
    bool found;
    ir_value_kind_t existing_kind = find_value_kind(context, id, &found);
    ir_value_t *existing = find_value(context, id);
    if (found)
    {
        if (existing_kind != kind)
            return 1;
        *out_value = existing;
        return 0;
    }

    *out_value = NULL;
    array_push(context->value_fixups,
               ((value_fixup_t){.slot = out_value, .id = id, .kind = kind}));
    return 0;
}

static int deserialize_value_reference(FILE *stream, deserialize_context_t *context, ir_value_t **out_value)
{
    return deserialize_value_record(stream, context, true, false, out_value);
}

static int deserialize_instruction(FILE *stream, deserialize_context_t *context, ir_inst_t **out_instruction)
{
    uint32_t encoded_opcode;
    READ_OR_FAIL(read_u32(stream, &encoded_opcode));
    if (encoded_opcode < IR_ADD || encoded_opcode > IR_PHI)
        return 1;

    ir_inst_t *instruction = ir_alloc(sizeof(*instruction));
    memset(instruction, 0, sizeof(*instruction));
    instruction->opcode = (ir_opcode_t)encoded_opcode;
    *out_instruction = instruction;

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
    case IR_LOAD:
    case IR_ALLOCA:
    case IR_CALL:
    case IR_PHI:
    {
        ir_value_t *result = &instruction->value;
        if (deserialize_value_record(stream, context, true, true, &result) ||
            instruction->value.kind != IR_VALUE_INSTRUCTION)
            return 1;
        break;
    }
    case IR_STORE:
    case IR_WRITE:
    case IR_BR:
    case IR_COND_BR:
    case IR_RET:
        break;
    default:
        return 1;
    }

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
        READ_OR_FAIL(deserialize_value_reference(stream, context, &instruction->binary.lhs));
        READ_OR_FAIL(deserialize_value_reference(stream, context, &instruction->binary.rhs));
        break;
    case IR_LOAD:
        READ_OR_FAIL(deserialize_value_reference(stream, context, &instruction->load.address));
        break;
    case IR_STORE:
        READ_OR_FAIL(deserialize_value_reference(stream, context, &instruction->store.address));
        READ_OR_FAIL(deserialize_value_reference(stream, context, &instruction->store.value));
        break;
    case IR_WRITE:
        READ_OR_FAIL(deserialize_value_reference(stream, context, &instruction->write.target));
        READ_OR_FAIL(deserialize_value_reference(stream, context, &instruction->write.value));
        break;
    case IR_ALLOCA:
    {
        ir_type_t *allocated_type = NULL;
        if (deserialize_type(stream, &allocated_type))
            return 1;
        free_type(allocated_type);
        if (!instruction->value.type || instruction->value.type->kind != IR_TYPE_POINTER)
            return 1;
        break;
    }
    case IR_BR:
    {
        uint64_t target_id;
        READ_OR_FAIL(read_u64(stream, &target_id));
        array_push(context->block_fixups,
                   ((block_fixup_t){.slot = &instruction->br.target, .id = target_id}));
        break;
    }
    case IR_COND_BR:
    {
        uint64_t true_id;
        uint64_t false_id;
        READ_OR_FAIL(deserialize_value_reference(stream, context, &instruction->cond_br.condition));
        READ_OR_FAIL(read_u64(stream, &true_id));
        READ_OR_FAIL(read_u64(stream, &false_id));
        array_push(context->block_fixups,
                   ((block_fixup_t){.slot = &instruction->cond_br.true_block, .id = true_id}));
        array_push(context->block_fixups,
                   ((block_fixup_t){.slot = &instruction->cond_br.false_block, .id = false_id}));
        break;
    }
    case IR_CALL:
    {
        size_t argument_count;
        READ_OR_FAIL(deserialize_value_reference(stream, context, &instruction->call.callee));
        READ_OR_FAIL(read_count(stream, &argument_count));
        array_create(ir_value_t *, instruction->call.arguments);
        for (size_t i = 0; i < argument_count; i++)
        {
            ir_value_t *argument = NULL;
            if (deserialize_value_reference(stream, context, &argument))
                return 1;
            array_push(instruction->call.arguments, argument);
        }
        break;
    }
    case IR_RET:
        READ_OR_FAIL(deserialize_value_reference(stream, context, &instruction->ret.value));
        break;
    case IR_PHI:
    {
        size_t incoming_count;
        READ_OR_FAIL(read_count(stream, &incoming_count));
        array_create(ir_incoming_t *, instruction->phi.incomings);
        for (size_t i = 0; i < incoming_count; i++)
        {
            ir_incoming_t *incoming = ir_alloc(sizeof(*incoming));
            memset(incoming, 0, sizeof(*incoming));
            uint64_t predecessor_id;
            if (read_u64(stream, &predecessor_id) ||
                deserialize_value_reference(stream, context, &incoming->value))
                return 1;
            array_push(context->block_fixups,
                       ((block_fixup_t){.slot = &incoming->predecessor, .id = predecessor_id}));
            array_push(instruction->phi.incomings, incoming);
        }
        break;
    }
    default:
        return 1;
    }

    return 0;
}

static int deserialize_block(FILE *stream, deserialize_context_t *context, ir_block_t **out_block)
{
    ir_block_t *block = ir_alloc(sizeof(*block));
    memset(block, 0, sizeof(*block));
    array_create(ir_inst_t *, block->instructions);

    size_t instruction_count;
    if (read_u64(stream, &block->id) || read_count(stream, &instruction_count))
    {
        array_free(block->instructions);
        return 1;
    }
    if (register_block(context, block))
    {
        array_free(block->instructions);
        return 1;
    }

    for (size_t i = 0; i < instruction_count; i++)
    {
        ir_inst_t *instruction = NULL;
        if (deserialize_instruction(stream, context, &instruction))
        {
            if (instruction)
                array_push(block->instructions, instruction);
            return 1;
        }
        array_push(block->instructions, instruction);
    }

    if (deserialize_instruction(stream, context, &block->terminator))
        return 1;
    *out_block = block;
    return 0;
}

static int deserialize_function(FILE *stream, deserialize_context_t *context, ir_module_t *module,
                                ir_function_t **out_function)
{
    ir_function_t *function = ir_alloc(sizeof(*function));
    memset(function, 0, sizeof(*function));
    function->module = module;
    array_create(ir_parameter_t *, function->parameters);
    array_create(ir_block_t *, function->blocks);
    array_push(module->functions, function);

    uint32_t encoded_kind;
    if (read_u64(stream, &function->value.id) || read_u32(stream, &encoded_kind) ||
        encoded_kind != IR_VALUE_FUNCTION || deserialize_type(stream, &function->value.type))
        return 1;
    function->value.kind = IR_VALUE_FUNCTION;
    if (register_value(context, &function->value))
    {
        free_type(function->value.type);
        function->value.type = NULL;
        return 1;
    }

    size_t name_length;
    if (read_count(stream, &name_length) || name_length > MAX_DECODED_NAME_LENGTH)
        return 1;
    char *name = malloc(name_length + 1);
    if (!name)
        return 1;
    if (read_bytes(stream, name, name_length))
    {
        free(name);
        return 1;
    }
    name[name_length] = '\0';
    function->name = name;

    if (deserialize_type(stream, &function->function_type) || function->function_type->kind != IR_TYPE_FUNCTION)
        return 1;

    size_t parameter_count;
    if (read_count(stream, &parameter_count))
        return 1;
    for (size_t i = 0; i < parameter_count; i++)
    {
        ir_parameter_t *parameter = ir_alloc(sizeof(*parameter));
        memset(parameter, 0, sizeof(*parameter));
        uint32_t parameter_kind;
        uint64_t index;
        if (read_u64(stream, &parameter->value.id) || read_u32(stream, &parameter_kind) ||
            parameter_kind != IR_VALUE_PARAMETER || read_u64(stream, &index) || index > SIZE_MAX ||
            deserialize_type(stream, &parameter->value.type))
            return 1;
        parameter->value.kind = IR_VALUE_PARAMETER;
        parameter->index = (size_t)index;
        if (register_value(context, &parameter->value))
        {
            free_type(parameter->value.type);
            parameter->value.type = NULL;
            return 1;
        }
        array_push(function->parameters, parameter);
    }

    size_t block_count;
    if (read_count(stream, &block_count))
        return 1;
    for (size_t i = 0; i < block_count; i++)
    {
        uint64_t block_id;
        if (read_u64(stream, &block_id))
            return 1;
        ir_block_t *block = find_block(context, block_id);
        if (!block || (block->function && block->function != function))
            return 1;
        block->function = function;
        array_push(function->blocks, block);
    }

    *out_function = function;
    return 0;
}

static void free_instruction_arrays(ir_inst_t *instruction)
{
    if (!instruction)
        return;

    switch (instruction->opcode)
    {
    case IR_CALL:
        if (instruction->call.arguments)
            array_free(instruction->call.arguments);
        break;
    case IR_PHI:
        if (instruction->phi.incomings)
            array_free(instruction->phi.incomings);
        break;
    default:
        break;
    }
}

static void free_partial_module(ir_module_t *module, deserialize_context_t *context)
{
    for (size_t i = 0; i < array_size(context->values); i++)
        free_type(context->values[i].value->type);

    for (size_t i = 0; i < array_size(context->blocks); i++)
    {
        ir_block_t *block = context->blocks[i].block;
        for (size_t j = 0; j < array_size(block->instructions); j++)
            free_instruction_arrays(block->instructions[j]);
        free_instruction_arrays(block->terminator);
        if (block->instructions)
            array_free(block->instructions);
    }

    for (size_t i = 0; i < array_size(module->functions); i++)
    {
        ir_function_t *function = module->functions[i];
        if (function->parameters)
            array_free(function->parameters);
        if (function->blocks)
            array_free(function->blocks);
        free_type(function->function_type);
        free((void *)function->name);
    }

    if (module->globals)
        array_free(module->globals);
    if (module->functions)
        array_free(module->functions);
}

static int resolve_fixups(deserialize_context_t *context)
{
    for (size_t i = 0; i < array_size(context->value_fixups); i++)
    {
        value_fixup_t *fixup = &context->value_fixups[i];
        bool found;
        ir_value_kind_t kind = find_value_kind(context, fixup->id, &found);
        ir_value_t *value = find_value(context, fixup->id);
        if (!found || !value || kind != fixup->kind)
            return 1;
        *fixup->slot = value;
    }

    for (size_t i = 0; i < array_size(context->block_fixups); i++)
    {
        block_fixup_t *fixup = &context->block_fixups[i];
        ir_block_t *block = find_block(context, fixup->id);
        if (!block)
            return 1;
        *fixup->slot = block;
    }

    for (size_t i = 0; i < array_size(context->blocks); i++)
        if (!context->blocks[i].block->function)
            return 1;

    return 0;
}

static void free_context(deserialize_context_t *context)
{
    if (context->values)
        array_free(context->values);
    if (context->blocks)
        array_free(context->blocks);
    if (context->value_fixups)
        array_free(context->value_fixups);
    if (context->block_fixups)
        array_free(context->block_fixups);
}

ir_module_t *ir_module_deserialize(FILE *stream)
{
    if (!stream)
        return NULL;

    uint64_t magic_number;
    uint64_t encoded_version;
    if (read_u64(stream, &magic_number) || read_u64(stream, &encoded_version) || magic_number != MAGIC_NUMBER ||
        VERSION_MAJOR(encoded_version) != 1)
        return NULL;

    ir_allocation_mark_t allocation_mark = ir_allocation_mark();
    deserialize_context_t context = {0};
    array_create(value_entry_t, context.values);
    array_create(block_entry_t, context.blocks);
    array_create(value_fixup_t, context.value_fixups);
    array_create(block_fixup_t, context.block_fixups);

    ir_module_t *module = ir_alloc(sizeof(*module));
    memset(module, 0, sizeof(*module));
    array_create(ir_global_t *, module->globals);
    array_create(ir_function_t *, module->functions);

    size_t global_count;
    if (read_count(stream, &global_count))
        goto fail;
    for (size_t i = 0; i < global_count; i++)
    {
        ir_global_t *global = ir_alloc(sizeof(*global));
        memset(global, 0, sizeof(*global));
        global->value.kind = IR_VALUE_GLOBAL;
        if (read_u64(stream, &global->value.id) || deserialize_type(stream, &global->value.type))
            goto fail;
        if (read_i64(stream, &global->initial_value) || register_value(&context, &global->value))
        {
            free_type(global->value.type);
            global->value.type = NULL;
            goto fail;
        }
        array_push(module->globals, global);
    }

    size_t block_count;
    if (read_count(stream, &block_count))
        goto fail;
    for (size_t i = 0; i < block_count; i++)
    {
        ir_block_t *block = NULL;
        if (deserialize_block(stream, &context, &block))
            goto fail;
    }

    size_t function_count;
    if (read_count(stream, &function_count))
        goto fail;
    for (size_t i = 0; i < function_count; i++)
    {
        ir_function_t *function = NULL;
        if (deserialize_function(stream, &context, module, &function))
            goto fail;
    }

    if (resolve_fixups(&context))
        goto fail;

    free_context(&context);
    return module;

fail:
    free_partial_module(module, &context);
    free_context(&context);
    ir_allocation_rewind(allocation_mark);
    return NULL;
}
