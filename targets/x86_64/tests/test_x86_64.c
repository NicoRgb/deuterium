#include "testing.h"

#include "deuterium/targets/x86_64.h"

#include <stdlib.h>
#include <string.h>

static test_result_t x86_64_empty_module_emits_text_section(void)
{
    ir_module_t module = {0};
    array_create(ir_function_t *, module.functions);
    char *assembly = NULL;
    size_t size = 0;
    FILE *stream = open_memstream(&assembly, &size);
    TEST_ASSERT(stream != NULL);
    x86_64_assembly_print_to(stream, &module);
    TEST_ASSERT_EQ(0, fclose(stream));
    TEST_ASSERT_STR_EQ(".section .text\n\n", assembly);
    free(assembly);
    array_free(module.functions);
    TEST_SUCCESS();
}

static test_result_t x86_64_empty_function_emits_global_symbol(void)
{
    ir_module_t module = {0};
    ir_function_t function = {.name = "sample"};
    array_create(ir_function_t *, module.functions);
    array_create(ir_block_t *, function.blocks);
    array_push(module.functions, &function);
    char *assembly = NULL;
    size_t size = 0;
    FILE *stream = open_memstream(&assembly, &size);
    TEST_ASSERT(stream != NULL);
    x86_64_assembly_print_to(stream, &module);
    TEST_ASSERT_EQ(0, fclose(stream));
    TEST_ASSERT(strstr(assembly, ".global sample\nsample:\n") != NULL);
    free(assembly);
    array_free(function.blocks);
    array_free(module.functions);
    TEST_SUCCESS();
}

void register_x86_64_tests(void)
{
    TEST_REGISTER(x86_64_empty_module_emits_text_section);
    TEST_REGISTER(x86_64_empty_function_emits_global_symbol);
}
