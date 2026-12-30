#include "test_util.h"
#include "yp_backend.h"
#include "yp_config.h"
#include "yp_queue.h"
#include "yp_worker.h"
#include "yp_util.h"
#include <unistd.h>

static void test_missing_backend(void) {
    char resolved[512] = {0};
    int res = yp_backend_detect("/nonexistent/bin/fake_downloader_xyz", resolved, sizeof(resolved), NULL, 0);
    TEST_ASSERT_INT_EQ(res, -1);
}

static void test_invalid_url(void) {
    char backend[512] = {0};
    TEST_ASSERT_INT_EQ(yp_backend_detect("yt-dlp", backend, sizeof(backend), NULL, 0), 0);

    struct yp_media_info info;
    char err[512] = {0};
    int res = yp_backend_inspect(backend, "https://invalid-url-that-does-not-exist-12345.com/video", false, &info, err, sizeof(err));
    TEST_ASSERT(res != 0);
    TEST_ASSERT(err[0] != '\0');
}

static void test_queue_and_worker_integration(void) {
    struct yp_config cfg;
    yp_config_init_default(&cfg);
    cfg.max_concurrent = 2;

    struct yp_queue q;
    TEST_ASSERT_INT_EQ(yp_queue_init(&q), 0);

    // Add tasks
    uint32_t t1 = yp_queue_add_task(&q, "https://httpbin.org/status/200", "0", "/tmp", "test1.bin", false, true, 1, 1, false);
    TEST_ASSERT(t1 > 0);

    struct yp_pool pool;
    int pool_res = yp_pool_start(&pool, &q, &cfg, 1, NULL, NULL);
    TEST_ASSERT_INT_EQ(pool_res, 0);

    // Cancel t1
    yp_queue_cancel(&q, t1);

    yp_queue_wait_all(&q);
    yp_pool_stop(&pool);

    struct yp_task *task = yp_queue_find_unlocked(&q, t1);
    TEST_ASSERT(task != NULL);
    TEST_ASSERT(task->state == YP_STATE_CANCELLED || task->state == YP_STATE_FAILED || task->state == YP_STATE_COMPLETED);

    yp_queue_destroy(&q);
}

int main(void) {
    printf("=== Running Backend Integration Tests ===\n");
    RUN_TEST(test_missing_backend);
    RUN_TEST(test_invalid_url);
    RUN_TEST(test_queue_and_worker_integration);
    printf("Result: %d/%d passed\n\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed > 0 ? 1 : 0;
}
