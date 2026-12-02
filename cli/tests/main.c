#include "testing.h"

void register_arguments_tests(void);

int main(void)
{
    register_arguments_tests();
    int result = run_tests();
    free_tests();
    return result;
}
