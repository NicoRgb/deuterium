#include "testing.h"

#include "error.h"
#include "lexer.h"
#include "tokstream.h"

static test_result_t tokstream_peek_does_not_consume(void)
{
    const char *input = "alpha 23 + beta";
    init_errors("tokstream", input);
    init_lexer();
    tokstream_init(input);

    token_t *first = tok_peek();
    TEST_ASSERT_EQ(TOKTYPE_IDENTIFIER, first->type);
    TEST_ASSERT_STR_EQ("alpha", first->text);
    TEST_ASSERT_EQ(first, tok_peek());
    TEST_ASSERT_EQ(first, tok_next());
    TEST_ASSERT_EQ(TOKTYPE_INTLIT, tok_peek()->type);
    TEST_ASSERT_EQ(TOKTYPE_INTLIT, tok_next()->type);
    TEST_ASSERT_EQ(TOKTYPE_PLUS, tok_next()->type);
    TEST_ASSERT_EQ(TOKTYPE_IDENTIFIER, tok_next()->type);
    TEST_ASSERT_EQ(TOKTYPE_EOF, tok_next()->type);
    TEST_SUCCESS();
}

static test_result_t tokstream_nth_peek_and_checkpoint_restore(void)
{
    const char *input = "int value = 7";
    init_errors("tokstream", input);
    init_lexer();
    tokstream_init(input);

    size_t checkpoint = tokstream_checkpoint();
    token_t *third = tok_peek_nth(3);
    TEST_ASSERT_EQ(TOKTYPE_EQUAL, third->type);
    TEST_ASSERT_EQ(checkpoint, tokstream_checkpoint());
    TEST_ASSERT_EQ(TOKTYPE_KW_INT, tok_next()->type);
    TEST_ASSERT_EQ(TOKTYPE_IDENTIFIER, tok_next()->type);
    TEST_ASSERT_EQ(third, tok_next());

    tokstream_restore(checkpoint);
    TEST_ASSERT_EQ(TOKTYPE_KW_INT, tok_next()->type);
    TEST_ASSERT_EQ(TOKTYPE_IDENTIFIER, tok_next()->type);
    TEST_ASSERT_EQ(TOKTYPE_EQUAL, tok_next()->type);
    TEST_SUCCESS();
}

static test_result_t tokstream_expect_accepts_one_of_types(void)
{
    const char *input = "return value";
    init_errors("tokstream", input);
    init_lexer();
    tokstream_init(input);

    TEST_ASSERT_NE(NULL, tok_expect_n(2, TOKTYPE_KW_INT, TOKTYPE_KW_RETURN));
    TEST_ASSERT_EQ(0, has_errors());
    TEST_ASSERT_EQ(TOKTYPE_IDENTIFIER, tok_next()->type);
    TEST_SUCCESS();
}

static test_result_t tokstream_expect_reports_mismatch(void)
{
    const char *input = "value";
    init_errors("tokstream", input);
    init_lexer();
    tokstream_init(input);

    TEST_ASSERT_NE(NULL, tok_expect(TOKTYPE_KW_INT));
    TEST_ASSERT_EQ(1, has_errors());
    TEST_SUCCESS();
}

void register_tokstream_tests(void)
{
    TEST_REGISTER(tokstream_peek_does_not_consume);
    TEST_REGISTER(tokstream_nth_peek_and_checkpoint_restore);
    TEST_REGISTER(tokstream_expect_accepts_one_of_types);
    TEST_REGISTER(tokstream_expect_reports_mismatch);
}
