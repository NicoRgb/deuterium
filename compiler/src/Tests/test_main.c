#include "testing.h"

void register_lexer_tests(void);
void register_tokstream_tests(void);
void register_hashtable_tests(void);
void register_arguments_tests(void);

int main(void)
{
    register_lexer_tests();
    register_tokstream_tests();
    register_hashtable_tests();
    register_arguments_tests();

    int result = run_tests();
    free_tests();
    return result;
}
