//Test runner.

#include <stdlib.h>

#include "test.h"

int test_checks = 0;
int test_failures = 0;
int tests_run = 0;
int tests_failed = 0;

int main(void)
{
    printf("telemetry\n");
    run_telemetry_tests();
    printf("alert JSON\n");
    run_alert_tests();

    printf("\n%d of %d tests passed (%d checks, %d failed)\n",
           tests_run - tests_failed, tests_run, test_checks, test_failures);
    puts(tests_failed == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED");
    return test_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
