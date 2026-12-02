#include "testing.h"

#include "deuterium/cli/arguments.h"

static test_result_t arguments_parse_long_output_and_multiple_inputs(void)
{
    char *argv[] = {"deuterium", "--output", "program.s", "first.c", "second.c"};
    compiler_config_t config;

    TEST_ASSERT_EQ(1, parse_arguments(5, argv, &config));
    TEST_ASSERT_EQ(COMPILER_MODE_COMPILE, config.mode);
    TEST_ASSERT_EQ(COMPILER_VERBOSITY_NORMAL, config.verbosity);
    TEST_ASSERT_STR_EQ("program.s", config.outfile);
    TEST_ASSERT_EQ(2, array_size(config.infiles));
    TEST_ASSERT_STR_EQ("first.c", config.infiles[0]);
    TEST_ASSERT_STR_EQ("second.c", config.infiles[1]);
    free_argument_config(&config);
    TEST_SUCCESS();
}

static test_result_t arguments_accept_attached_short_output(void)
{
    char *argv[] = {"deuterium", "-oprogram.s", "input.c"};
    compiler_config_t config;

    TEST_ASSERT_EQ(1, parse_arguments(3, argv, &config));
    TEST_ASSERT_STR_EQ("program.s", config.outfile);
    TEST_ASSERT_EQ(1, array_size(config.infiles));
    free_argument_config(&config);
    TEST_SUCCESS();
}

static test_result_t arguments_treat_tokens_after_double_dash_as_inputs(void)
{
    char *argv[] = {"deuterium", "--", "-source.c"};
    compiler_config_t config;

    TEST_ASSERT_EQ(1, parse_arguments(3, argv, &config));
    TEST_ASSERT_EQ(1, array_size(config.infiles));
    TEST_ASSERT_STR_EQ("-source.c", config.infiles[0]);
    free_argument_config(&config);
    TEST_SUCCESS();
}

static test_result_t arguments_support_short_flags_in_a_group(void)
{
    char *argv[] = {"deuterium", "-vv", "input.c"};
    compiler_config_t config;

    TEST_ASSERT_EQ(1, parse_arguments(3, argv, &config));
    TEST_ASSERT_EQ(COMPILER_VERBOSITY_VERBOSE, config.verbosity);
    free_argument_config(&config);
    TEST_SUCCESS();
}

static test_result_t arguments_support_all_log_levels(void)
{
    char *argv[] = {"deuterium", "--log-level=debug", "input.c"};
    compiler_config_t config;

    TEST_ASSERT_EQ(1, parse_arguments(3, argv, &config));
    TEST_ASSERT_EQ(COMPILER_VERBOSITY_DEBUG, config.verbosity);
    free_argument_config(&config);

    char *quiet_argv[] = {"deuterium", "-q", "input.c"};
    TEST_ASSERT_EQ(1, parse_arguments(3, quiet_argv, &config));
    TEST_ASSERT_EQ(COMPILER_VERBOSITY_QUIET, config.verbosity);
    free_argument_config(&config);

    char *verbose_argv[] = {"deuterium", "--verbose", "input.c"};
    TEST_ASSERT_EQ(1, parse_arguments(3, verbose_argv, &config));
    TEST_ASSERT_EQ(COMPILER_VERBOSITY_VERBOSE, config.verbosity);
    free_argument_config(&config);

    char *normal_argv[] = {"deuterium", "--log-level", "normal", "input.c"};
    TEST_ASSERT_EQ(1, parse_arguments(4, normal_argv, &config));
    TEST_ASSERT_EQ(COMPILER_VERBOSITY_NORMAL, config.verbosity);
    free_argument_config(&config);
    TEST_SUCCESS();
}

static test_result_t arguments_accept_help_and_version_modes(void)
{
    char *help_argv[] = {"deuterium", "--help"};
    compiler_config_t config;
    TEST_ASSERT_EQ(1, parse_arguments(2, help_argv, &config));
    TEST_ASSERT_EQ(COMPILER_MODE_HELP, config.mode);
    free_argument_config(&config);

    char *version_argv[] = {"deuterium", "-V"};
    TEST_ASSERT_EQ(1, parse_arguments(2, version_argv, &config));
    TEST_ASSERT_EQ(COMPILER_MODE_VERSION, config.mode);
    free_argument_config(&config);
    TEST_SUCCESS();
}

static test_result_t arguments_keep_the_legacy_version_short_flag(void)
{
    char *argv[] = {"deuterium", "-m"};
    compiler_config_t config;
    TEST_ASSERT_EQ(1, parse_arguments(2, argv, &config));
    TEST_ASSERT_EQ(COMPILER_MODE_VERSION, config.mode);
    free_argument_config(&config);
    TEST_SUCCESS();
}

void register_arguments_tests(void)
{
    TEST_REGISTER(arguments_parse_long_output_and_multiple_inputs);
    TEST_REGISTER(arguments_accept_attached_short_output);
    TEST_REGISTER(arguments_treat_tokens_after_double_dash_as_inputs);
    TEST_REGISTER(arguments_support_short_flags_in_a_group);
    TEST_REGISTER(arguments_support_all_log_levels);
    TEST_REGISTER(arguments_accept_help_and_version_modes);
    TEST_REGISTER(arguments_keep_the_legacy_version_short_flag);
}
