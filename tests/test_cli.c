#include "test_util.h"
#include "yp_cli.h"

static void test_cli_download_args(void) {
    char *argv[] = { "yp", "download", "-f", "22", "-o", "myvideo.mp4", "-d", "/tmp/downloads", "--max-concurrent", "5", "-N", "16", "http://example.com/v1", "http://example.com/v2" };
    int argc = sizeof(argv) / sizeof(argv[0]);

    struct yp_cli_opts opts;
    TEST_ASSERT_INT_EQ(yp_cli_parse(argc, argv, &opts), 0);
    TEST_ASSERT_INT_EQ(opts.cmd, YP_CMD_DOWNLOAD);
    TEST_ASSERT_STR_EQ(opts.custom_format, "22");
    TEST_ASSERT_STR_EQ(opts.output_filename, "myvideo.mp4");
    TEST_ASSERT_STR_EQ(opts.output_dir, "/tmp/downloads");
    TEST_ASSERT_INT_EQ(opts.max_concurrent, 5);
    TEST_ASSERT_INT_EQ(opts.concurrent_fragments, 16);
    TEST_ASSERT_INT_EQ(opts.url_count, 2);
    TEST_ASSERT_STR_EQ(opts.urls[0], "http://example.com/v1");
    TEST_ASSERT_STR_EQ(opts.urls[1], "http://example.com/v2");

    yp_cli_free_opts(&opts);

    {
        char *mp3_argv[] = { "yp", "--mp3", "https://youtu.be/abc123" };
        struct yp_cli_opts mp3_opts;
        TEST_ASSERT_INT_EQ(yp_cli_parse(3, mp3_argv, &mp3_opts), 0);
        TEST_ASSERT(mp3_opts.audio_mp3 == true);
        TEST_ASSERT_INT_EQ(mp3_opts.url_count, 1);
        TEST_ASSERT_STR_EQ(mp3_opts.urls[0], "https://youtu.be/abc123");
        yp_cli_free_opts(&mp3_opts);
    }
    {
        char *cookie_argv[] = { "yp", "--cookies", "/tmp/cookies.txt", "--cookies-from-browser", "chrome", "https://youtu.be/abc123" };
        struct yp_cli_opts cookie_opts;
        TEST_ASSERT_INT_EQ(yp_cli_parse(6, cookie_argv, &cookie_opts), 0);
        TEST_ASSERT_STR_EQ(cookie_opts.cookies_file, "/tmp/cookies.txt");
        TEST_ASSERT_STR_EQ(cookie_opts.cookies_from_browser, "chrome");
        TEST_ASSERT_INT_EQ(cookie_opts.url_count, 1);
        yp_cli_free_opts(&cookie_opts);
    }
}

static void test_cli_subcommands(void) {
    {
        char *argv[] = { "yp", "info", "-j", "http://example.com/info" };
        struct yp_cli_opts opts;
        TEST_ASSERT_INT_EQ(yp_cli_parse(4, argv, &opts), 0);
        TEST_ASSERT_INT_EQ(opts.cmd, YP_CMD_INFO);
        TEST_ASSERT(opts.json_output == true);
        TEST_ASSERT_INT_EQ(opts.url_count, 1);
        yp_cli_free_opts(&opts);
    }
    {
        char *argv[] = { "yp", "formats", "http://example.com/fmt" };
        struct yp_cli_opts opts;
        TEST_ASSERT_INT_EQ(yp_cli_parse(3, argv, &opts), 0);
        TEST_ASSERT_INT_EQ(opts.cmd, YP_CMD_FORMATS);
        TEST_ASSERT_INT_EQ(opts.url_count, 1);
        yp_cli_free_opts(&opts);
    }
    {
        char *argv[] = { "yp", "cancel", "42" };
        struct yp_cli_opts opts;
        TEST_ASSERT_INT_EQ(yp_cli_parse(3, argv, &opts), 0);
        TEST_ASSERT_INT_EQ(opts.cmd, YP_CMD_CANCEL);
        TEST_ASSERT_STR_EQ(opts.target_id, "42");
        yp_cli_free_opts(&opts);
    }
}

int main(void) {
    printf("=== Running CLI Argument Parser Tests ===\n");
    RUN_TEST(test_cli_download_args);
    RUN_TEST(test_cli_subcommands);
    printf("Result: %d/%d passed\n\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed > 0 ? 1 : 0;
}
