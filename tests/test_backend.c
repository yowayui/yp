#include "test_util.h"
#include "yp_backend.h"

static void test_parse_progress(void) {
    const char *line = "YP_PROGRESS: 45.2%| 10.50MiB| 23.20MiB| 5.12MiB/s|00:02|downloading";
    struct yp_progress prog;
    memset(&prog, 0, sizeof(prog));

    int res = yp_backend_parse_progress_line(line, &prog);
    TEST_ASSERT_INT_EQ(res, 0);
    TEST_ASSERT(prog.percent > 45.1 && prog.percent < 45.3);
    TEST_ASSERT_STR_EQ(prog.speed, "5.12MiB/s");
    TEST_ASSERT_STR_EQ(prog.eta, "00:02");
    TEST_ASSERT_STR_EQ(prog.status, "downloading");
    TEST_ASSERT(prog.downloaded_bytes > 10000000);
    TEST_ASSERT(prog.total_bytes > 20000000);

    const char *line7 = "YP_PROGRESS: 50.0%| 5.00MiB| 10.00MiB| 1.00MiB/s|00:05|downloading|Sample Video Title";
    struct yp_progress prog7;
    memset(&prog7, 0, sizeof(prog7));
    TEST_ASSERT_INT_EQ(yp_backend_parse_progress_line(line7, &prog7), 0);
    TEST_ASSERT_STR_EQ(prog7.title, "Sample Video Title");
}

static void test_backend_detect(void) {
    char path[512] = {0};
    char version[128] = {0};
    int res = yp_backend_detect("yt-dlp", path, sizeof(path), version, sizeof(version));
    TEST_ASSERT_INT_EQ(res, 0);
    TEST_ASSERT(path[0] != '\0');
    TEST_ASSERT(version[0] != '\0');
}

static void test_spotify_resolve(void) {
    char resolved_url[1024] = {0};
    char title[512] = {0};

    // Non-spotify URL returns -1 immediately
    TEST_ASSERT_INT_EQ(yp_backend_resolve_spotify("https://youtube.com/watch?v=123", resolved_url, sizeof(resolved_url), NULL, 0), -1);

    // Spotify track resolution
    int res = yp_backend_resolve_spotify("https://open.spotify.com/track/4cOdK2wGLETKBW3PvgPWqT", resolved_url, sizeof(resolved_url), title, sizeof(title));
    if (res == 0) {
        TEST_ASSERT(strstr(resolved_url, "ytsearch1:") != NULL);
        TEST_ASSERT(strstr(title, "Never Gonna Give You Up") != NULL);
    }
}

int main(void) {
    printf("=== Running Backend Adapter Tests ===\n");
    RUN_TEST(test_parse_progress);
    RUN_TEST(test_backend_detect);
    RUN_TEST(test_spotify_resolve);
    printf("Result: %d/%d passed\n\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed > 0 ? 1 : 0;
}
