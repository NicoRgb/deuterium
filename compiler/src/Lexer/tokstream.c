#include "tokstream.h"
#include "array.h"

#include <string.h>
#include <stdarg.h>

array_t(token_t *) token_buffer = NULL_ARRAY;
size_t token_head_index = 0;

array_t(token_t) forged_tokens = NULL_ARRAY;

const char *g_text = NULL;

static int token_has_owned_text(const token_t *token)
{
    return token->type >= TOKTYPE_IDENTIFIER && token->type <= TOKTYPE_KW_FOR;
}

void tokstream_init(const char *text)
{
    if (token_buffer)
    {
        for (size_t i = 0; i < array_size(token_buffer); ++i)
        {
            token_t *token = token_buffer[i];
            if (token_has_owned_text(token))
                free(token->text);
            free(token);
        }
        array_free(token_buffer);
    }

    if (forged_tokens)
        array_free(forged_tokens);

    g_text = text;
    token_head_index = 0;
    array_create(token_t *, token_buffer);
    array_create(token_t, forged_tokens);
}

size_t tokstream_checkpoint(void)
{
    return token_head_index;
}

void tokstream_restore(size_t checkpoint)
{
    token_head_index = checkpoint;
}

token_t *tok_next(void)
{
    ASSERT(g_text);
    ASSERT(token_buffer);

    if (array_size(token_buffer) <= token_head_index)
    {
        token_t *tok = malloc(sizeof(*tok));
        if (!tok)
        {
            log_error("failed to allocate memory");
            exit(EXIT_FAILURE);
        }

        lex(g_text, tok);
        array_push(token_buffer, tok);
    }

    return token_buffer[token_head_index++];
}

token_t *tok_peek(void)
{
    return tok_peek_nth(1);
}

token_t *tok_peek_nth(size_t n)
{
    ASSERT(g_text);
    ASSERT(token_buffer);
    ASSERT(n >= 1);

    size_t i = token_head_index + n - 1;

    while (array_size(token_buffer) <= i)
    {
        token_t *tok = malloc(sizeof(*tok));
        if (!tok)
        {
            log_error("failed to allocate memory");
            exit(EXIT_FAILURE);
        }

        lex(g_text, tok);
        array_push(token_buffer, tok);
    }

    return token_buffer[i];
}

token_t *tok_expect(token_type_t type)
{
    return tok_expect_n(1, type);
}

token_t *tok_expect_n(size_t n, ...)
{
    token_t *tok = tok_next();
    if (!tok)
        return NULL;

    char msg[MAX_ERROR_MSG];
    strcpy(msg, "expected ");

    va_list args;
    va_start(args, n);
    for (size_t i = 0; i < n; i++)
    {
        token_type_t type = va_arg(args, token_type_t);
        if (tok->type == type)
        {
            va_end(args);
            return tok;
        }

        size_t _n = MAX_ERROR_MSG - strlen(msg) - 1;
        strncat(msg, token_type_error_names[type], _n);

        if (i < n - 1)
            strncat(msg, ", ", _n);
    }
    va_end(args);

    position_t start = {.col = 0, .row = 0};
    position_t end = {.col = 0, .row = 0};

    if (token_head_index >= 2)
    {
        token_t *prev_tok = token_buffer[token_head_index - 2];
        start = prev_tok->start;
        end = prev_tok->end;
    }

    push_error(&start, &end, msg);
    return tok;
}

void tok_free(token_t *tok)
{
    ASSERT(tok);

#ifndef NDEBUG
    for (size_t i = 0; i < array_size(token_buffer); i++)
    {
        if (token_buffer[i] == tok)
        {
            log_error("tok_free called on token still in buffer");
            exit(EXIT_FAILURE);
        }
    }
#endif

    if (token_has_owned_text(tok))
        free(tok->text);

    free(tok);
}

token_t *tok_forge(token_type_t type, char *text)
{
    token_t tok;
    tok.type = type;
    tok.text = text;

    array_push(forged_tokens, tok);
    return &forged_tokens[array_size(forged_tokens) - 1];
}
