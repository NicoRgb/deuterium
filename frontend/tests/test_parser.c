#include "testing.h"

#include "deuterium/frontend/error.h"
#include "deuterium/frontend/parser.h"
#include "deuterium/frontend/sema.h"
#include "deuterium/frontend/tokstream.h"

static test_result_t parser_accepts_function_definition(void)
{
    const char *source = "int main() { return 7; }";
    init_errors("test.c", source);
    init_lexer();
    tokstream_init(source);
    AST_node_t *ast = parse();
    TEST_ASSERT(ast != NULL);
    TEST_ASSERT_EQ(0, has_errors());
    TEST_SUCCESS();
}

static test_result_t parser_accepts_if_else_and_loop_syntax(void)
{
    const char *source = "int f(int x) { while (x) { if (x > 1) x--; else return x; } return 0; }";
    init_errors("test.c", source);
    init_lexer();
    tokstream_init(source);
    AST_node_t *ast = parse();
    TEST_ASSERT(ast != NULL);
    TEST_ASSERT_EQ(0, has_errors());
    TEST_SUCCESS();
}

void register_parser_tests(void)
{
    TEST_REGISTER(parser_accepts_function_definition);
    TEST_REGISTER(parser_accepts_if_else_and_loop_syntax);
}
