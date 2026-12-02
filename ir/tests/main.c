#include "testing.h"

void register_ir_tests(void);

int main(void)
{
    register_ir_tests();
    int result = run_tests();
    free_tests();
    return result;
}
