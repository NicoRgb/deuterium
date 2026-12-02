#include "testing.h"

void register_x86_64_tests(void);

int main(void)
{
    register_x86_64_tests();
    int result = run_tests();
    free_tests();
    return result;
}
