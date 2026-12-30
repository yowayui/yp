#include "test_util.h"
#include "yp_process.h"
#include <unistd.h>

static void test_process_sync(void) {
    const char *const argv[] = { "echo", "hello yp", NULL };
    char *out = NULL;
    char *err = NULL;
    int exit_code = -1;

    int res = yp_process_run_sync(argv, &out, &err, &exit_code, 5);
    TEST_ASSERT_INT_EQ(res, 0);
    TEST_ASSERT_INT_EQ(exit_code, 0);
    TEST_ASSERT(out != NULL);
    TEST_ASSERT(strstr(out, "hello yp") != NULL);

    free(out);
    free(err);
}

static int line_counter(const char *line, void *user) {
    int *count = (int *)user;
    if (line && *line) (*count)++;
    return 0;
}

static void test_process_stream(void) {
    const char *const argv[] = { "sh", "-c", "printf 'line1\nline2\nline3\n'", NULL };
    struct yp_subprocess proc;
    TEST_ASSERT_INT_EQ(yp_process_spawn(argv, &proc, true, true), 0);

    int count = 0;
    int res = yp_process_stream_lines(&proc, line_counter, &count, NULL, NULL, 5, NULL);
    TEST_ASSERT_INT_EQ(res, 0);
    TEST_ASSERT_INT_EQ(count, 3);

    int exit_code = 0;
    yp_process_wait(proc.pid, &exit_code);
    TEST_ASSERT_INT_EQ(exit_code, 0);
}

int main(void) {
    printf("=== Running Process Subsystem Tests ===\n");
    RUN_TEST(test_process_sync);
    RUN_TEST(test_process_stream);
    printf("Result: %d/%d passed\n\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed > 0 ? 1 : 0;
}
