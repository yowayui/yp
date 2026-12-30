#include "test_util.h"
#include "yp_config.h"
#include <unistd.h>

static void test_config_defaults(void) {
    struct yp_config cfg;
    TEST_ASSERT_INT_EQ(yp_config_init_default(&cfg), 0);
    TEST_ASSERT_INT_EQ(cfg.max_concurrent, 3);
    TEST_ASSERT_INT_EQ(cfg.retry_count, 3);
    TEST_ASSERT_INT_EQ(cfg.retry_delay, 5);
    TEST_ASSERT_INT_EQ(cfg.concurrent_fragments, YP_DEFAULT_CONCURRENT_FRAGMENTS);
    TEST_ASSERT_STR_EQ(cfg.default_format, YP_DEFAULT_FORMAT);
    TEST_ASSERT(cfg.download_dir[0] != '\0');
}

static void test_config_save_load(void) {
    struct yp_config cfg;
    yp_config_init_default(&cfg);
    cfg.max_concurrent = 7;
    cfg.retry_count = 5;
    strcpy(cfg.default_format, "bestaudio");
    strcpy(cfg.cookies_file, "/tmp/cookies.txt");
    strcpy(cfg.cookies_from_browser, "firefox");

    const char *tmp_path = "/tmp/yp_test_config.ini";
    TEST_ASSERT_INT_EQ(yp_config_save(&cfg, tmp_path), 0);

    struct yp_config loaded;
    TEST_ASSERT_INT_EQ(yp_config_load(&loaded, tmp_path), 0);
    TEST_ASSERT_INT_EQ(loaded.max_concurrent, 7);
    TEST_ASSERT_INT_EQ(loaded.retry_count, 5);
    TEST_ASSERT_STR_EQ(loaded.default_format, "bestaudio");
    TEST_ASSERT_STR_EQ(loaded.cookies_file, "/tmp/cookies.txt");
    TEST_ASSERT_STR_EQ(loaded.cookies_from_browser, "firefox");

    unlink(tmp_path);
}

int main(void) {
    printf("=== Running Config Tests ===\n");
    RUN_TEST(test_config_defaults);
    RUN_TEST(test_config_save_load);
    printf("Result: %d/%d passed\n\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed > 0 ? 1 : 0;
}
