#include "testing.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

typedef struct
{
    test_func_t function;
    const char *name;
} test_case_t;

static test_case_t *test_cases;
static size_t test_count;
static size_t test_capacity;

void test_register(test_func_t function, const char *name)
{
    if (!function || !name)
    {
        fputs("invalid test registration\n", stderr);
        exit(EXIT_FAILURE);
    }

    if (test_count == test_capacity)
    {
        size_t capacity = test_capacity ? test_capacity * 2 : 16;
        test_case_t *cases = realloc(test_cases, capacity * sizeof(*cases));
        if (!cases)
        {
            fputs("unable to allocate test registry\n", stderr);
            exit(EXIT_FAILURE);
        }

        test_cases = cases;
        test_capacity = capacity;
    }

    test_cases[test_count++] = (test_case_t){function, name};
}

int run_tests(void)
{
    size_t passed = 0;
    size_t failed = 0;

    for (size_t i = 0; i < test_count; ++i)
    {
        clock_t start = clock();
        test_result_t result = test_cases[i].function();
        double elapsed_ms = 1000.0 * (double)(clock() - start) / CLOCKS_PER_SEC;

        if (result.status == TEST_STATUS_PASSED)
        {
            ++passed;
            printf("[PASS] %s (%.2f ms)\n", test_cases[i].name, elapsed_ms);
        }
        else
        {
            ++failed;
            printf("[FAIL] %s\n", test_cases[i].name);
            printf("       %s:%d: assertion failed: %s\n",
                   result.file ? result.file : "<unknown>",
                   result.line,
                   result.expression ? result.expression : "<unknown>");
        }
    }

    printf("\n%zu tests: %zu passed, %zu failed\n",
           test_count,
           passed,
           failed);
    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

void free_tests(void)
{
    free(test_cases);
    test_cases = NULL;
    test_count = 0;
    test_capacity = 0;
}
