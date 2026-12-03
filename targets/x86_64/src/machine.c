#include "deuterium/targets/machine.h"

Arena x86_64_asm_arena;

void *x86_64_asm_alloc(size_t size)
{
    void *result = arena_alloc(&x86_64_asm_arena, size);
    if (!result)
    {
        log_error("failed to allocate memory");
        exit(EXIT_FAILURE);
    }

    return result;
}

const x86_64_abi_t X86_64_SYSV_ABI = {
    .integer_return_register = X86_64_REG_RAX,
};
