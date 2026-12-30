#include "test_util.h"
#include "yp_storage.h"
#include <unistd.h>

static void test_storage_roundtrip_and_recovery(void) {
    const char *path = "/tmp/yp_test_tasks.json";
    struct yp_task tasks[2];
    memset(tasks, 0, sizeof(tasks));

    tasks[0].id = 1;
    strcpy(tasks[0].url, "https://example.com/video1");
    strcpy(tasks[0].title, "Test Video 1");
    tasks[0].state = YP_STATE_COMPLETED;
    tasks[0].progress_percent = 100.0;

    tasks[1].id = 2;
    strcpy(tasks[1].url, "https://example.com/video2");
    strcpy(tasks[1].title, "Test Video 2");
    tasks[1].state = YP_STATE_DOWNLOADING; // Interrupted task
    tasks[1].progress_percent = 45.0;

    TEST_ASSERT_INT_EQ(yp_storage_save_tasks(path, tasks, 2), 0);

    struct yp_task *loaded = NULL;
    size_t count = 0;
    TEST_ASSERT_INT_EQ(yp_storage_load_tasks(path, &loaded, &count), 0);
    TEST_ASSERT_INT_EQ(count, 2);
    TEST_ASSERT_INT_EQ(loaded[0].id, 1);
    TEST_ASSERT_INT_EQ(loaded[0].state, YP_STATE_COMPLETED);

    // Interrupted task must recover to PAUSED
    TEST_ASSERT_INT_EQ(loaded[1].id, 2);
    TEST_ASSERT_INT_EQ(loaded[1].state, YP_STATE_PAUSED);

    free(loaded);
    unlink(path);
}

int main(void) {
    printf("=== Running Storage & Recovery Tests ===\n");
    RUN_TEST(test_storage_roundtrip_and_recovery);
    printf("Result: %d/%d passed\n\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed > 0 ? 1 : 0;
}
