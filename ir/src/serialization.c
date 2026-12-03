#include "array.h"
#include "hlir/hlir.h"

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define WRITE_OR_FAIL(operation)                                                                                       \
    do                                                                                                                 \
    {                                                                                                                  \
        if ((operation) != 0)                                                                                          \
            return 1;                                                                                                  \
    } while (0)

static int write_bytes(FILE *stream, const void *data, size_t size)
{
    return !stream || (size != 0 && fwrite(data, 1, size, stream) != size);
}

static int read_bytes(FILE *stream, void *data, size_t size)
{
    return !stream || (size != 0 && fread(data, 1, size, stream) != size);
}

static int write_u8(FILE *stream, uint8_t value)
{
    return write_bytes(stream, &value, sizeof(value));
}
static int read_u8(FILE *stream, uint8_t *value)
{
    return read_bytes(stream, value, sizeof(*value));
}
static int write_u32(FILE *stream, uint32_t value)
{
    return write_bytes(stream, &value, sizeof(value));
}
static int read_u32(FILE *stream, uint32_t *value)
{
    return read_bytes(stream, value, sizeof(*value));
}
static int write_u64(FILE *stream, uint64_t value)
{
    return write_bytes(stream, &value, sizeof(value));
}
static int read_u64(FILE *stream, uint64_t *value)
{
    return read_bytes(stream, value, sizeof(*value));
}
static int write_i64(FILE *stream, int64_t value)
{
    return write_bytes(stream, &value, sizeof(value));
}
static int read_i64(FILE *stream, int64_t *value)
{
    return read_bytes(stream, value, sizeof(*value));
}
static int write_bool(FILE *stream, bool value)
{
    return write_u8(stream, value ? 1 : 0);
}
static int read_bool(FILE *stream, bool *value)
{
    uint8_t encoded;
    if (read_u8(stream, &encoded) || encoded > 1)
        return 1;
    *value = encoded != 0;
    return 0;
}

#define VERSION_ENCODE(major, minor, patch)                                                                            \
    ((((uint64_t)(major) & 0xFFFFFFFFULL) << 32) | (((uint64_t)(minor) & 0xFFFFULL) << 16) |                           \
     (((uint64_t)(patch) & 0xFFFFULL)))

#define VERSION_MAJOR(ver) ((uint32_t)(((ver) >> 32) & 0xFFFFFFFFULL))
#define VERSION_MINOR(ver) ((uint16_t)(((ver) >> 16) & 0xFFFFULL))
#define VERSION_PATCH(ver) ((uint16_t)((ver) & 0xFFFFULL))

#define MAGIC_NUMBER 0x50C7E3A6D7AAB38F

static int serialize_type(FILE *stream, const ir_type_t *type)
{
    if (!stream || !type)
        return 1;

    WRITE_OR_FAIL(write_u8(stream, (uint8_t)type->kind));

    switch (type->kind)
    {
    case IR_TYPE_VOID:
        break;
    case IR_TYPE_INTEGER:
        WRITE_OR_FAIL(write_u32(stream, type->integer.bits));
        break;
    case IR_TYPE_ARRAY:
        WRITE_OR_FAIL(write_u64(stream, type->array.size));
        if (!serialize_type(stream, type->array.element))
            return 1;
        break;
    case IR_TYPE_POINTER:
        if (!serialize_type(stream, type->pointer.dest))
            return 1;
        break;
    case IR_TYPE_FUNCTION:
        if (serialize_type(stream, type->function.return_type))
            return 1;
        WRITE_OR_FAIL(write_u64(stream, array_size(type->function.parameter_types)));
        for (size_t i = 0; i < array_size(type->function.parameter_types); i++)
            if (serialize_type(stream, type->function.parameter_types[i]))
                return 1;
        break;
    default:
        return 1;
    }
    return 0;
}

static int serialize_value(FILE *stream, const ir_value_t *value)
{
    WRITE_OR_FAIL(write_bool(stream, value != NULL));
    if (!value)
        return 0;

    WRITE_OR_FAIL(write_u64(stream, value->id));
    WRITE_OR_FAIL(write_u32(stream, (uint32_t)value->kind));
    WRITE_OR_FAIL(write_bool(stream, value->type != NULL));
    if (value->type && serialize_type(stream, value->type))
        return 1;

    if (value->kind == IR_VALUE_CONSTANT)
        WRITE_OR_FAIL(write_i64(stream, ((const ir_constant_t *)value)->value));

    return 0;
}

static int serialize_instruction(FILE *stream, const ir_inst_t *instruction)
{
    if (!stream || !instruction)
        return 1;

    WRITE_OR_FAIL(write_u32(stream, (uint32_t)instruction->opcode));
    WRITE_OR_FAIL(serialize_value(stream, &instruction->value));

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
        WRITE_OR_FAIL(serialize_value(stream, instruction->binary.lhs));
        WRITE_OR_FAIL(serialize_value(stream, instruction->binary.rhs));
        break;
    case IR_LOAD:
        WRITE_OR_FAIL(serialize_value(stream, instruction->load.address));
        break;
    case IR_STORE:
        WRITE_OR_FAIL(serialize_value(stream, instruction->store.address));
        WRITE_OR_FAIL(serialize_value(stream, instruction->store.value));
        break;
    case IR_WRITE:
        WRITE_OR_FAIL(serialize_value(stream, instruction->write.target));
        WRITE_OR_FAIL(serialize_value(stream, instruction->write.value));
        break;
    case IR_ALLOCA:
        if (!instruction->value.type || instruction->value.type->kind != IR_TYPE_POINTER ||
            !instruction->value.type->pointer.dest)
            return 1;
        if (serialize_type(stream, instruction->value.type->pointer.dest))
            return 1;
        break;
    case IR_BR:
        if (!instruction->br.target)
            return 1;
        WRITE_OR_FAIL(write_u64(stream, instruction->br.target->id));
        break;
    case IR_COND_BR:
        if (!instruction->cond_br.true_block || !instruction->cond_br.false_block)
            return 1;
        WRITE_OR_FAIL(serialize_value(stream, instruction->cond_br.condition));
        WRITE_OR_FAIL(write_u64(stream, instruction->cond_br.true_block->id));
        WRITE_OR_FAIL(write_u64(stream, instruction->cond_br.false_block->id));
        break;
    case IR_CALL:
        WRITE_OR_FAIL(serialize_value(stream, instruction->call.callee));
        WRITE_OR_FAIL(write_u64(stream, array_size(instruction->call.arguments)));
        for (size_t i = 0; i < array_size(instruction->call.arguments); i++)
            WRITE_OR_FAIL(serialize_value(stream, instruction->call.arguments[i]));
        break;
    case IR_RET:
        WRITE_OR_FAIL(serialize_value(stream, instruction->ret.value));
        break;
    case IR_PHI:
        WRITE_OR_FAIL(write_u64(stream, array_size(instruction->phi.incomings)));
        for (size_t i = 0; i < array_size(instruction->phi.incomings); i++)
        {
            const ir_incoming_t *incoming = instruction->phi.incomings[i];
            if (!incoming || !incoming->predecessor || !incoming->value)
                return 1;
            WRITE_OR_FAIL(write_u64(stream, incoming->predecessor->id));
            WRITE_OR_FAIL(serialize_value(stream, incoming->value));
        }
        break;
    default:
        return 1;
    }
    return 0;
}

static int serialize_blocks(FILE *stream, const ir_function_t *function)
{
    for (size_t b = 0; b < array_size(function->blocks); b++)
    {
        const ir_block_t *block = function->blocks[b];
        if (!block)
            return 1;
        WRITE_OR_FAIL(write_u64(stream, block->id));
        WRITE_OR_FAIL(write_u64(stream, array_size(block->instructions)));
        WRITE_OR_FAIL(write_bool(stream, block->terminator != NULL));

        for (size_t i = 0; i < array_size(block->instructions); i++)
            if (serialize_instruction(stream, block->instructions[i]))
                return 1;

        if (block->terminator && serialize_instruction(stream, block->terminator))
            return 1;
    }
    return 0;
}

static int serialize_function(FILE *stream, const ir_function_t *function)
{
    if (!stream || !function || !function->name || !function->function_type || !function->parameters ||
        !function->blocks)
        return 1;

    size_t name_length = strlen(function->name);

    WRITE_OR_FAIL(write_u64(stream, function->value.id));
    WRITE_OR_FAIL(write_u32(stream, (uint32_t)function->value.kind));
    WRITE_OR_FAIL(serialize_type(stream, function->value.type));
    WRITE_OR_FAIL(write_u64(stream, (uint64_t)name_length));
    WRITE_OR_FAIL(write_bytes(stream, function->name, name_length));
    WRITE_OR_FAIL(serialize_type(stream, function->function_type));

    WRITE_OR_FAIL(write_u64(stream, (uint64_t)array_size(function->parameters)));
    for (size_t i = 0; i < array_size(function->parameters); i++)
    {
        const ir_parameter_t *parameter = function->parameters[i];
        if (!parameter)
            return 1;

        WRITE_OR_FAIL(write_u64(stream, parameter->value.id));
        WRITE_OR_FAIL(write_u32(stream, (uint32_t)parameter->value.kind));
        WRITE_OR_FAIL(write_u64(stream, (uint64_t)parameter->index));
        WRITE_OR_FAIL(serialize_type(stream, parameter->value.type));
    }

    WRITE_OR_FAIL(write_u64(stream, (uint64_t)array_size(function->blocks)));
    return serialize_blocks(stream, function);
}

int ir_module_serialize(FILE *stream, const ir_module_t *module)
{
    if (!stream || !module || !module->globals || !module->functions)
        return 1;

    WRITE_OR_FAIL(write_u64(stream, MAGIC_NUMBER));
    WRITE_OR_FAIL(write_u64(stream, VERSION_ENCODE(1, 0, 0)));

    WRITE_OR_FAIL(write_u64(stream, array_size(module->globals)));

    for (size_t i = 0; i < array_size(module->globals); i++)
    {
        const ir_global_t *global = module->globals[i];
        if (!global)
            return 1;

        WRITE_OR_FAIL(write_u64(stream, global->value.id));
        WRITE_OR_FAIL(write_u32(stream, (uint32_t)global->value.kind));
        WRITE_OR_FAIL(serialize_type(stream, global->value.type));
        WRITE_OR_FAIL(write_i64(stream, global->initial_value));
    }

    WRITE_OR_FAIL(write_u64(stream, array_size(module->functions)));
    for (size_t i = 0; i < array_size(module->functions); i++)
        if (!module->functions[i] || serialize_function(stream, module->functions[i]))
            return 1;

    return 0;
}

ir_module_t *ir_module_deserialize(FILE *stream)
{
    (void)stream;
    // TODO: read the binary IR format and rebuild pointer references.
    return NULL;
}
