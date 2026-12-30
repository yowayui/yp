#ifndef TEST_UTIL_H
#define TEST_UTIL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_tests_run = 0;
static int g_tests_failed = 0;

#define TEST_ASSERT(cond) do { \
    if (!(cond)) { \
        printf("  [FAIL] %s:%d: Assertion failed: %s\n", __FILE__, __LINE__, #cond); \
        g_tests_failed++; \
        return; \
    } \
} while (0)

#define TEST_ASSERT_STR_EQ(a, b) do { \
    const char *sa = (a); \
    const char *sb = (b); \
    if (!sa || !sb || strcmp(sa, sb) != 0) { \
        printf("  [FAIL] %s:%d: Expected '%s' == '%s'\n", __FILE__, __LINE__, sa ? sa : "NULL", sb ? sb : "NULL"); \
        g_tests_failed++; \
        return; \
    } \
} while (0)

#define TEST_ASSERT_INT_EQ(a, b) do { \
    long long va = (long long)(a); \
    long long vb = (long long)(b); \
    if (va != vb) { \
        printf("  [FAIL] %s:%d: Expected %lld == %lld\n", __FILE__, __LINE__, va, vb); \
        g_tests_failed++; \
        return; \
    } \
} while (0)

#define RUN_TEST(fn) do { \
    g_tests_run++; \
    int before = g_tests_failed; \
    printf("[TEST] %s...", #fn); \
    fn(); \
    if (g_tests_failed == before) { \
        printf(" PASS\n"); \
    } \
} while (0)

#endif /* TEST_UTIL_H */
