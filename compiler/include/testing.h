#pragma once

#include <stddef.h>
#include <string.h>

typedef enum
{
    TEST_STATUS_PASSED,
    TEST_STATUS_FAILED
} test_status_t;

typedef struct
{
    test_status_t status;
    const char *file;
    const char *expression;
    int line;
} test_result_t;

typedef test_result_t (*test_func_t)(void);

void test_register(test_func_t func, const char *name);
int run_tests(void);
void free_tests(void);

#define TEST_ASSERT(expression)                                      \
    do                                                                \
    {                                                                 \
        if (!(expression))                                            \
            return (test_result_t){TEST_STATUS_FAILED, __FILE__,      \
                                   #expression, __LINE__};             \
    } while (0)

#define TEST_ASSERT_EQ(expected, actual) TEST_ASSERT((expected) == (actual))
#define TEST_ASSERT_NE(expected, actual) TEST_ASSERT((expected) != (actual))

#define TEST_ASSERT_STR_EQ(expected, actual)                          \
    do                                                                \
    {                                                                 \
        const char *test_expected = (expected);                        \
        const char *test_actual = (actual);                            \
        if (!test_expected || !test_actual ||                          \
            strcmp(test_expected, test_actual) != 0)                   \
            return (test_result_t){TEST_STATUS_FAILED, __FILE__,      \
                                   "strings are equal", __LINE__};     \
    } while (0)

#define TEST_SUCCESS() \
    return (test_result_t){TEST_STATUS_PASSED, NULL, NULL, 0}

#define TEST_REGISTER(function) test_register((function), #function)
