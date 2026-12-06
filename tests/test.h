//Unit test helpers

#ifndef TEST_H
#define TEST_H

#include <math.h>
#include <stdio.h>
#include <string.h>

extern int test_checks;   // checks run so far
extern int test_failures; // checks that failed
extern int tests_run;     // test functions run so far
extern int tests_failed;  // test functions with at least one failed check

#define CHECK(cond) \
    do { \
        test_checks++; \
        if (!(cond)) { \
            test_failures++; \
            printf("      check failed at %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        } \
    } while (0)

#define CHECK_INT(actual, expected) \
    do { \
        long long a_ = (actual), e_ = (expected); \
        test_checks++; \
        if (a_ != e_) { \
            test_failures++; \
            printf("      check failed at %s:%d: %s is %lld, expected %lld\n", \
                    __FILE__, __LINE__, #actual, a_, e_); \
        } \
    } while (0)

#define CHECK_DBL(actual, expected) \
    do { \
        double a_ = (actual), e_ = (expected); \
        test_checks++; \
        if (fabs(a_ - e_) > 1e-9) { \
            test_failures++; \
            printf("      check failed at %s:%d: %s is %g, expected %g\n", \
                    __FILE__, __LINE__, #actual, a_, e_); \
        } \
    } while (0)

#define CHECK_STR(actual, expected) \
    do { \
        const char *a_ = (actual), *e_ = (expected); \
        test_checks++; \
        if (a_ == NULL || strcmp(a_, e_) != 0) { \
            test_failures++; \
            printf("      check failed at %s:%d: %s is \"%s\", expected \"%s\"\n", \
                    __FILE__, __LINE__, #actual, a_ ? a_ : "(null)", e_); \
        } \
    } while (0)

// True if the text contains the given part.
#define CHECK_CONTAINS(text, part) \
    do { \
        const char *t_ = (text), *p_ = (part); \
        test_checks++; \
        if (t_ == NULL || strstr(t_, p_) == NULL) { \
            test_failures++; \
            printf("      check failed at %s:%d: \"%s\" does not contain \"%s\"\n", \
                    __FILE__, __LINE__, t_ ? t_ : "(null)", p_); \
        } \
    } while (0)

// Runs one test function and prints PASS or FAIL for it. Details of any
// failed checks are printed above the FAIL line.
#define RUN(test) \
    do { \
        int checks_before_ = test_checks; \
        int failures_before_ = test_failures; \
        test(); \
        int checks_ = test_checks - checks_before_; \
        int failed_ = test_failures - failures_before_; \
        tests_run++; \
        if (failed_ == 0) { \
            printf("  PASS  %s (%d checks)\n", #test, checks_); \
        } else { \
            tests_failed++; \
            printf("  FAIL  %s (%d of %d checks failed)\n", #test, failed_, checks_); \
        } \
    } while (0)

void run_telemetry_tests(void);
void run_alert_tests(void);

#endif
