#include "testing.h"

void register_hashtable_tests(void);

int main(void)
{
    register_hashtable_tests();
    int result = run_tests();
    free_tests();
    return result;
}
