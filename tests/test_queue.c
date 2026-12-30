#include "test_util.h"
#include "yp_queue.h"

static void test_state_transitions(void) {
    TEST_ASSERT(yp_is_valid_transition(YP_STATE_QUEUED, YP_STATE_INSPECTING));
    TEST_ASSERT(yp_is_valid_transition(YP_STATE_QUEUED, YP_STATE_PAUSED));
    TEST_ASSERT(yp_is_valid_transition(YP_STATE_INSPECTING, YP_STATE_READY));
    TEST_ASSERT(yp_is_valid_transition(YP_STATE_READY, YP_STATE_DOWNLOADING));
    TEST_ASSERT(yp_is_valid_transition(YP_STATE_DOWNLOADING, YP_STATE_PAUSED));
    TEST_ASSERT(yp_is_valid_transition(YP_STATE_PAUSED, YP_STATE_QUEUED));
    TEST_ASSERT(yp_is_valid_transition(YP_STATE_DOWNLOADING, YP_STATE_RETRYING));
    TEST_ASSERT(yp_is_valid_transition(YP_STATE_RETRYING, YP_STATE_DOWNLOADING));
    TEST_ASSERT(yp_is_valid_transition(YP_STATE_DOWNLOADING, YP_STATE_FINALIZING));
    TEST_ASSERT(yp_is_valid_transition(YP_STATE_FINALIZING, YP_STATE_COMPLETED));
    TEST_ASSERT(yp_is_valid_transition(YP_STATE_DOWNLOADING, YP_STATE_CANCELLED));

    // Invalid transition
    TEST_ASSERT(!yp_is_valid_transition(YP_STATE_COMPLETED, YP_STATE_DOWNLOADING));
    TEST_ASSERT(!yp_is_valid_transition(YP_STATE_COMPLETED, YP_STATE_QUEUED));
}

static void test_queue_lifecycle(void) {
    struct yp_queue q;
    TEST_ASSERT_INT_EQ(yp_queue_init(&q), 0);

    uint32_t id1 = yp_queue_add_task(&q, "http://example.com/1", "mp4", "/tmp", "1.mp4", false, false, 3, 5, false);
    uint32_t id2 = yp_queue_add_task(&q, "http://example.com/2", "mp4", "/tmp", "2.mp4", false, false, 3, 5, false);
    TEST_ASSERT_INT_EQ(id1, 1);
    TEST_ASSERT_INT_EQ(id2, 2);

    struct yp_task *t1 = yp_queue_pop_work(&q);
    TEST_ASSERT(t1 != NULL);
    TEST_ASSERT_INT_EQ(t1->id, 1);

    yp_queue_task_finished(&q);

    // Pause and Resume
    TEST_ASSERT_INT_EQ(yp_queue_pause(&q, 2), 0);
    struct yp_task *t2 = yp_queue_find_unlocked(&q, 2);
    TEST_ASSERT(t2 != NULL);
    TEST_ASSERT_INT_EQ(t2->state, YP_STATE_PAUSED);

    TEST_ASSERT_INT_EQ(yp_queue_resume(&q, 2), 0);
    TEST_ASSERT_INT_EQ(t2->state, YP_STATE_QUEUED);

    // Cancel
    TEST_ASSERT_INT_EQ(yp_queue_cancel(&q, 2), 0);
    TEST_ASSERT_INT_EQ(t2->state, YP_STATE_CANCELLED);

    // Remove
    TEST_ASSERT_INT_EQ(yp_queue_remove(&q, 2), 0);
    TEST_ASSERT(yp_queue_find_unlocked(&q, 2) == NULL);

    yp_queue_destroy(&q);
}

int main(void) {
    printf("=== Running Queue & State Tests ===\n");
    RUN_TEST(test_state_transitions);
    RUN_TEST(test_queue_lifecycle);
    printf("Result: %d/%d passed\n\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed > 0 ? 1 : 0;
}
