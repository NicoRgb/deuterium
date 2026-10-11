#include "testing.h"

#include "error.h"
#include "lexer.h"

#include <stdlib.h>
#include <string.h>

static int lex_is(const char *input, token_type_t expected_type, const char *expected_text)
{
    token_t token = {0};
    int result = lex(input, &token);
    int matches = result == (expected_type != TOKTYPE_EOF) && token.type == expected_type &&
                  ((!expected_text && !token.text) ||
                   (expected_text && token.text && strcmp(expected_text, token.text) == 0));

    if (token.type == TOKTYPE_IDENTIFIER || token.type == TOKTYPE_INTLIT)
        free(token.text);

    return matches;
}

static test_result_t lexer_recognizes_each_keyword(void)
{
    static const struct
    {
        const char *text;
        token_type_t type;
    } cases[] = {
        {"int", TOKTYPE_KW_INT}, {"void", TOKTYPE_KW_VOID}, {"return", TOKTYPE_KW_RETURN},
        {"if", TOKTYPE_KW_IF}, {"else", TOKTYPE_KW_ELSE}, {"while", TOKTYPE_KW_WHILE},
        {"for", TOKTYPE_KW_FOR}};

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        init_lexer();
        TEST_ASSERT(lex_is(cases[i].text, cases[i].type, cases[i].text));
    }
    TEST_SUCCESS();
}

static test_result_t lexer_keyword_prefixes_are_identifiers(void)
{
    init_lexer();
    TEST_ASSERT(lex_is("integer", TOKTYPE_IDENTIFIER, "integer"));
    init_lexer();
    TEST_ASSERT(lex_is("return_value", TOKTYPE_IDENTIFIER, "return_value"));
    init_lexer();
    TEST_ASSERT(lex_is("while2", TOKTYPE_IDENTIFIER, "while2"));
    TEST_SUCCESS();
}

static test_result_t lexer_accepts_identifier_boundaries(void)
{
    init_lexer();
    TEST_ASSERT(lex_is("_", TOKTYPE_IDENTIFIER, "_"));
    init_lexer();
    TEST_ASSERT(lex_is("__x9", TOKTYPE_IDENTIFIER, "__x9"));
    init_lexer();
    TEST_ASSERT(lex_is("ABCDEFGHIJKLMNOPQRSTUVWXYZ", TOKTYPE_IDENTIFIER,
                       "ABCDEFGHIJKLMNOPQRSTUVWXYZ"));
    TEST_SUCCESS();
}

static test_result_t lexer_grows_long_identifier_buffer(void)
{
    char input[257];
    memset(input, 'a', sizeof(input) - 1);
    input[sizeof(input) - 1] = '\0';
    init_lexer();

    token_t token = {0};
    TEST_ASSERT_EQ(1, lex(input, &token));
    TEST_ASSERT_EQ(TOKTYPE_IDENTIFIER, token.type);
    TEST_ASSERT_EQ(strlen(input), strlen(token.text));
    TEST_ASSERT_STR_EQ(input, token.text);
    free(token.text);
    TEST_SUCCESS();
}

static test_result_t lexer_reads_decimal_integer_literals(void)
{
    init_lexer();
    TEST_ASSERT(lex_is("0", TOKTYPE_INTLIT, "0"));
    init_lexer();
    TEST_ASSERT(lex_is("00042", TOKTYPE_INTLIT, "00042"));
    init_lexer();
    TEST_ASSERT(lex_is("2147483648", TOKTYPE_INTLIT, "2147483648"));
    TEST_SUCCESS();
}

static test_result_t lexer_grows_long_integer_buffer(void)
{
    char input[193];
    memset(input, '9', sizeof(input) - 1);
    input[sizeof(input) - 1] = '\0';
    init_lexer();

    token_t token = {0};
    TEST_ASSERT_EQ(1, lex(input, &token));
    TEST_ASSERT_EQ(TOKTYPE_INTLIT, token.type);
    TEST_ASSERT_EQ(strlen(input), strlen(token.text));
    TEST_ASSERT_STR_EQ(input, token.text);
    free(token.text);
    TEST_SUCCESS();
}

static test_result_t lexer_recognizes_delimiters(void)
{
    const token_type_t expected[] = {
        TOKTYPE_LPAREN, TOKTYPE_RPAREN, TOKTYPE_LBRACE, TOKTYPE_RBRACE,
        TOKTYPE_LBRACKET, TOKTYPE_RBRACKET, TOKTYPE_SEMICOLON, TOKTYPE_COMMA,
        TOKTYPE_DOT, TOKTYPE_QUESTION, TOKTYPE_COLON};
    const char *input = "(){}[];,.?:";

    init_lexer();
    init_errors("lexer", input);
    for (size_t i = 0; input[i] != '\0'; ++i)
    {
        token_t token = {0};
        TEST_ASSERT_EQ(1, lex(input, &token));
        TEST_ASSERT_EQ(expected[i], token.type);
    }
    TEST_ASSERT_EQ(0, has_errors());
    TEST_SUCCESS();
}

static test_result_t lexer_uses_longest_match_for_operators(void)
{
    const char *input = "++ -- -> ... <<= >>= == != <= >= && || += -= *= /= %= &= ^= |=";
    const token_type_t expected[] = {
        TOKTYPE_PLUS_PLUS, TOKTYPE_MINUS_MINUS, TOKTYPE_ARROW, TOKTYPE_ELLIPSIS,
        TOKTYPE_LEFT_ASSIGN, TOKTYPE_RIGHT_ASSIGN, TOKTYPE_EQUAL_EQUAL, TOKTYPE_NOT_EQUAL,
        TOKTYPE_LESS_EQUAL, TOKTYPE_GREATER_EQUAL, TOKTYPE_AND_AND, TOKTYPE_OR_OR,
        TOKTYPE_ADD_ASSIGN, TOKTYPE_SUB_ASSIGN, TOKTYPE_MUL_ASSIGN, TOKTYPE_DIV_ASSIGN,
        TOKTYPE_MOD_ASSIGN, TOKTYPE_AND_ASSIGN, TOKTYPE_XOR_ASSIGN, TOKTYPE_OR_ASSIGN};

    init_lexer();
    init_errors("lexer", input);
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i)
    {
        token_t token = {0};
        TEST_ASSERT_EQ(1, lex(input, &token));
        TEST_ASSERT_EQ(expected[i], token.type);
    }
    TEST_ASSERT_EQ(0, has_errors());
    TEST_SUCCESS();
}

static test_result_t lexer_reads_single_character_operators(void)
{
    const char *input = "+ - * / % = < > ! & | ^ ~";
    const token_type_t expected[] = {
        TOKTYPE_PLUS, TOKTYPE_MINUS, TOKTYPE_STAR, TOKTYPE_SLASH, TOKTYPE_PERCENT,
        TOKTYPE_EQUAL, TOKTYPE_LESS, TOKTYPE_GREATER, TOKTYPE_BANG, TOKTYPE_AMPERSAND,
        TOKTYPE_PIPE, TOKTYPE_CARET, TOKTYPE_TILDE};

    init_lexer();
    init_errors("lexer", input);
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i)
    {
        token_t token = {0};
        TEST_ASSERT_EQ(1, lex(input, &token));
        TEST_ASSERT_EQ(expected[i], token.type);
    }
    TEST_ASSERT_EQ(0, has_errors());
    TEST_SUCCESS();
}

static test_result_t lexer_tracks_columns_and_newlines(void)
{
    const char *input = "int x\n  return";
    init_lexer();

    token_t token = {0};
    TEST_ASSERT_EQ(1, lex(input, &token));
    TEST_ASSERT_EQ(TOKTYPE_KW_INT, token.type);
    TEST_ASSERT_EQ(0, token.start.row);
    TEST_ASSERT_EQ(0, token.start.col);
    TEST_ASSERT_EQ(3, token.end.col);

    TEST_ASSERT_EQ(1, lex(input, &token));
    TEST_ASSERT_EQ(TOKTYPE_IDENTIFIER, token.type);
    TEST_ASSERT_EQ(4, token.start.col);
    free(token.text);

    TEST_ASSERT_EQ(1, lex(input, &token));
    TEST_ASSERT_EQ(TOKTYPE_KW_RETURN, token.type);
    TEST_ASSERT_EQ(1, token.start.row);
    TEST_ASSERT_EQ(2, token.start.col);
    TEST_ASSERT_EQ(8, token.end.col);
    free(token.text);
    TEST_SUCCESS();
}

static test_result_t lexer_skips_mixed_whitespace(void)
{
    const char *input = " \t\r\n\t42";
    init_lexer();

    token_t token = {0};
    TEST_ASSERT_EQ(1, lex(input, &token));
    TEST_ASSERT_EQ(TOKTYPE_INTLIT, token.type);
    TEST_ASSERT_STR_EQ("42", token.text);
    TEST_ASSERT_EQ(1, token.start.row);
    free(token.text);
    TEST_SUCCESS();
}

static test_result_t lexer_returns_invalid_tokens_and_diagnostics(void)
{
    const char *input = "@";
    init_lexer();
    init_errors("lexer", input);

    token_t token = {0};
    TEST_ASSERT_EQ(1, lex(input, &token));
    TEST_ASSERT_EQ(TOKTYPE_INVALID, token.type);
    TEST_ASSERT_EQ(NULL, token.text);
    TEST_ASSERT_EQ(1, has_errors());
    TEST_ASSERT_EQ(0, token.start.col);
    TEST_ASSERT_EQ(1, token.end.col);
    TEST_SUCCESS();
}

static test_result_t lexer_repeats_eof_without_advancing(void)
{
    init_lexer();
    token_t token = {0};
    TEST_ASSERT_EQ(0, lex("", &token));
    TEST_ASSERT_EQ(TOKTYPE_EOF, token.type);
    TEST_ASSERT_EQ(0, lex("", &token));
    TEST_ASSERT_EQ(TOKTYPE_EOF, token.type);
    TEST_SUCCESS();
}

void register_lexer_tests(void)
{
    TEST_REGISTER(lexer_recognizes_each_keyword);
    TEST_REGISTER(lexer_keyword_prefixes_are_identifiers);
    TEST_REGISTER(lexer_accepts_identifier_boundaries);
    TEST_REGISTER(lexer_grows_long_identifier_buffer);
    TEST_REGISTER(lexer_reads_decimal_integer_literals);
    TEST_REGISTER(lexer_grows_long_integer_buffer);
    TEST_REGISTER(lexer_recognizes_delimiters);
    TEST_REGISTER(lexer_uses_longest_match_for_operators);
    TEST_REGISTER(lexer_reads_single_character_operators);
    TEST_REGISTER(lexer_tracks_columns_and_newlines);
    TEST_REGISTER(lexer_skips_mixed_whitespace);
    TEST_REGISTER(lexer_returns_invalid_tokens_and_diagnostics);
    TEST_REGISTER(lexer_repeats_eof_without_advancing);
}
