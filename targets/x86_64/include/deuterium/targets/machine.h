#pragma once

#include "external/arena.h"
#include "hlir/hlir.h"

#include <stdbool.h>
#include <stdint.h>

typedef uint32_t x86_64_vreg_t;

#define X86_64_VREG_INVALID UINT32_MAX

typedef enum
{
    X86_64_REG_RAX,
    X86_64_REG_RBX,
    X86_64_REG_RCX,
    X86_64_REG_RDX,
    X86_64_REG_RSI,
    X86_64_REG_RDI,
    X86_64_REG_R8,
    X86_64_REG_R9,
    X86_64_REG_R10,
    X86_64_REG_R11,
    X86_64_REG_R12,
    X86_64_REG_R13,
    X86_64_REG_R14,
    X86_64_REG_R15,
    X86_64_REG_COUNT
} x86_64_reg_t;

typedef struct
{
    x86_64_reg_t integer_return_register;
} x86_64_abi_t;

extern const x86_64_abi_t X86_64_SYSV_ABI;

typedef enum
{
    X86_64_VALUE_KIND_CONSTANT,
    X86_64_VALUE_KIND_VREG
} x86_64_value_kind_t;

typedef enum
{
    X86_64_LOCATION_VREG,
    X86_64_MACHINE_LOCATION_REGISTER,
    X86_64_MACHINE_LOCATION_STACK_SLOT
} x86_64_machine_location_kind_t;

typedef struct
{
    x86_64_machine_location_kind_t kind;
    union
    {
        x86_64_vreg_t vreg;
        x86_64_reg_t reg;
        size_t stack_slot;
    } value;
} x86_64_machine_location_t;

typedef struct
{
    x86_64_value_kind_t kind;
    union
    {
        int64_t constant;
        x86_64_vreg_t vreg;
    };
} x86_64_value_t;

typedef enum
{
    X86_64_INST_RET,
    X86_64_INST_MOV,
    X86_64_INST_ADD,
    X86_64_INST_SUB,
    X86_64_INST_MUL,
    X86_64_INST_DIV,
    X86_64_INST_REM
} x86_64_inst_type_t;

typedef struct
{
    x86_64_inst_type_t instruction;
    union
    {
        struct
        {
            x86_64_value_t *value;
        } ret;

        struct
        {
            x86_64_machine_location_t destination;
            x86_64_value_t *value;
        } mov;

        struct
        {
            x86_64_vreg_t result;
            x86_64_value_t *lhs;
            x86_64_value_t *rhs;
        } binary;
    };
} x86_64_inst_t;

typedef struct
{
    struct _x86_64_function *function;
    static_array_t(x86_64_inst_t *) instructions;
    ir_block_id_t id;
} x86_64_label_t;

typedef struct _x86_64_function
{
    struct _x86_64_module *module;
    static_array_t(x86_64_label_t *) labels;
    const char *name;
    size_t frame_size;
} x86_64_function_t;

typedef struct _x86_64_module
{
    static_array_t(x86_64_function_t *) functions;
} x86_64_module_t;

typedef enum
{
    X86_64_LOCATION_REGISTER,
    X86_64_LOCATION_STACK
} x86_64_location_kind_t;

typedef struct
{
    x86_64_vreg_t vreg;
    size_t start;
    size_t end;
    bool returned;
    
    x86_64_location_kind_t location;
    union
    {
        x86_64_reg_t reg;
        size_t stack_slot;
    } assigned;
    ptrdiff_t stack_offset;
} x86_64_live_interval_t;

typedef struct
{
    x86_64_function_t *function;
    array_t(x86_64_live_interval_t) intervals;
    size_t stack_slot_count;
} x86_64_register_allocation_t;

extern Arena x86_64_asm_arena;

void *x86_64_asm_alloc(size_t size);

x86_64_module_t *select_instructions(ir_module_t *module);
x86_64_register_allocation_t *x86_64_allocate_registers(x86_64_function_t *function);
void x86_64_lower_frame(x86_64_register_allocation_t *allocation);
const x86_64_live_interval_t *x86_64_find_interval(const x86_64_register_allocation_t *allocation, x86_64_vreg_t vreg);
