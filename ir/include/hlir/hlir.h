#pragma once

#include "array.h"
#include "hashtable.h"

#include <stdio.h>

typedef enum
{
    IR_TYPE_VOID,
    IR_TYPE_INTEGER,
    IR_TYPE_ARRAY,
    IR_TYPE_POINTER,
    IR_TYPE_FUNCTION,
} ir_type_kind_t;

typedef struct _ir_type
{
    ir_type_kind_t kind;

    union
    {
        struct
        {
            unsigned bits;
        } integer;

        struct
        {
            struct _ir_type *dest;
        } pointer;

        struct
        {
            struct _ir_type *element;
            size_t size;
        } array;

        struct
        {
            struct _ir_type *return_type;
            static_array_t(struct _ir_type *) parameter_types;
        } function;
    };
} ir_type_t;

typedef enum
{
    IR_ADD = 1,
    IR_SUB = 2,
    IR_MUL = 3,
    IR_DIV = 4,
    IR_REM = 5,

    IR_LOAD = 6,
    IR_STORE = 7,
    IR_WRITE = 8,

    IR_ALLOCA = 9,

    IR_CMP_EQ = 10,
    IR_CMP_NE = 11,
    IR_CMP_LT = 12,
    IR_CMP_LE = 13,
    IR_CMP_GT = 14,
    IR_CMP_GE = 15,

    IR_BR = 16,
    IR_COND_BR = 17,
    IR_CALL = 18,
    IR_RET = 19,

    IR_PHI = 20
} ir_opcode_t;

typedef enum
{
    IR_VALUE_CONSTANT,
    IR_VALUE_GLOBAL,
    IR_VALUE_PARAMETER,
    IR_VALUE_FUNCTION,
    IR_VALUE_INSTRUCTION, // not safe to cast to ir_inst_t*

    IR_VALUE_LOCAL
} ir_value_kind_t;

typedef uint64_t ir_value_id_t;
typedef uint64_t ir_block_id_t;

typedef struct
{
    void *region;
    size_t count;
    ir_value_id_t next_value_id;
} ir_allocation_mark_t;

typedef struct ir_value
{
    ir_value_id_t id;
    ir_value_kind_t kind;
    ir_type_t *type;
} ir_value_t;

// packed because ir_value_t* can be casted to ir_constant_t* if kind is CONSTANT
typedef struct
{
    ir_value_t base;
    int64_t value;
} __attribute__((packed)) ir_constant_t;

typedef struct
{
    ir_value_t value;
    int64_t initial_value;
} __attribute__((packed)) ir_global_t;

typedef struct
{
    ir_value_t value;
} __attribute__((packed)) ir_local_t;

typedef struct
{
    ir_value_t value;

    size_t index;
} __attribute__((packed)) ir_parameter_t;

typedef struct
{
    struct _ir_function *function;
    ir_block_id_t id;

    array_t(struct _ir_inst *) instructions;
    struct _ir_inst *terminator;
} ir_block_t;

typedef struct
{
    ir_block_t *predecessor;
    ir_value_t *value;
} ir_incoming_t; // for phi

typedef struct _ir_inst
{
    ir_value_t value;

    ir_opcode_t opcode;

    union
    {
        struct
        {
            ir_value_t *lhs;
            ir_value_t *rhs;
        } binary;

        struct
        {
            ir_value_t *address;
        } load;

        struct
        {
            ir_value_t *address;
            ir_value_t *value;
        } store;

        struct
        {
            ir_value_t *target;
            ir_value_t *value;
        } write;

        struct
        {
            ir_block_t *target;
        } br;

        struct
        {
            ir_value_t *condition;
            ir_block_t *true_block;
            ir_block_t *false_block;
        } cond_br;

        struct
        {
            ir_value_t *value;
        } ret;

        struct
        {
            ir_value_t *callee;
            static_array_t(ir_value_t *) arguments;
        } call;

        struct
        {
            static_array_t(ir_incoming_t *) incomings;
        } phi;
    };
} ir_inst_t;

typedef struct
{
    hashtable_t table;
} symbol_ir_map_t;

typedef struct _ir_function
{
    ir_value_t value;

    const char *name;
    ir_type_t *function_type;

    struct _ir_module *module;

    array_t(ir_parameter_t *) parameters;
    array_t(ir_block_t *) blocks;

    symbol_ir_map_t bindings;
} ir_function_t;

typedef struct _ir_module
{
    array_t(ir_function_t *) functions;
    array_t(ir_global_t *) globals;

    symbol_ir_map_t bindings;
} ir_module_t;

void ssa_pass(ir_module_t *module);

void *ir_alloc(size_t size);
ir_value_id_t ir_generate_id(void);
ir_allocation_mark_t ir_allocation_mark(void);
void ir_allocation_rewind(ir_allocation_mark_t mark);
ir_constant_t *ir_constant_create_integer(int64_t value);
ir_inst_t *ir_instruction_create(ir_opcode_t opcode);
ir_value_t *ir_instruction_set_result(ir_inst_t *instruction, ir_type_t *type);
void ir_block_insert_instruction(ir_block_t *block, size_t index, ir_inst_t *instruction);

int ir_module_serialize(FILE *stream, const ir_module_t *module);
ir_module_t *ir_module_deserialize(FILE *stream);
int ir_module_has_serialization_magic(const void *data, size_t size);
