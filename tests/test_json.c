#include "test_util.h"
#include "yp_json.h"

static void test_json_primitives(void) {
    char err[128] = {0};
    const char *src = "{\"key\": \"value\", \"num\": 42.5, \"flag\": true, \"flag2\": false, \"empty\": null}";
    yp_json_val *v = yp_json_parse(src, err, sizeof(err));
    TEST_ASSERT(v != NULL);
    TEST_ASSERT_INT_EQ(v->type, YP_JSON_OBJECT);

    TEST_ASSERT_STR_EQ(yp_json_get_string(v, "key", NULL), "value");
    TEST_ASSERT_INT_EQ(yp_json_get_int(v, "num", 0), 42);
    TEST_ASSERT((yp_json_get_number(v, "num", 0) - 42.5) < 0.001);
    TEST_ASSERT(yp_json_get_bool(v, "flag", false) == true);
    TEST_ASSERT(yp_json_get_bool(v, "flag2", true) == false);

    yp_json_val *empty_val = yp_json_get(v, "empty");
    TEST_ASSERT(empty_val != NULL);
    TEST_ASSERT_INT_EQ(empty_val->type, YP_JSON_NULL);

    yp_json_free(v);
}

static void test_json_arrays(void) {
    char err[128] = {0};
    const char *src = "[1, 2, \"hello\", {\"inner\": 99}]";
    yp_json_val *v = yp_json_parse(src, err, sizeof(err));
    TEST_ASSERT(v != NULL);
    TEST_ASSERT_INT_EQ(v->type, YP_JSON_ARRAY);
    TEST_ASSERT_INT_EQ(yp_json_array_len(v), 4);

    yp_json_val *it0 = yp_json_array_get(v, 0);
    TEST_ASSERT(it0 && it0->type == YP_JSON_NUMBER);
    TEST_ASSERT_INT_EQ((int)it0->u.num_val, 1);

    yp_json_val *it2 = yp_json_array_get(v, 2);
    TEST_ASSERT(it2 && it2->type == YP_JSON_STRING);
    TEST_ASSERT_STR_EQ(it2->u.str_val, "hello");

    yp_json_val *it3 = yp_json_array_get(v, 3);
    TEST_ASSERT(it3 && it3->type == YP_JSON_OBJECT);
    TEST_ASSERT_INT_EQ(yp_json_get_int(it3, "inner", 0), 99);

    yp_json_free(v);
}

static void test_json_stringify(void) {
    yp_json_val *obj = yp_json_new_object();
    yp_json_object_add(obj, "title", yp_json_new_string("Test Video"));
    yp_json_object_add(obj, "id", yp_json_new_number(123));

    char *out = yp_json_stringify(obj);
    TEST_ASSERT(out != NULL);
    TEST_ASSERT(strstr(out, "\"title\": \"Test Video\"") != NULL);
    TEST_ASSERT(strstr(out, "\"id\": 123") != NULL);

    free(out);
    yp_json_free(obj);
}

int main(void) {
    printf("=== Running JSON Tests ===\n");
    RUN_TEST(test_json_primitives);
    RUN_TEST(test_json_arrays);
    RUN_TEST(test_json_stringify);
    printf("Result: %d/%d passed\n\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed > 0 ? 1 : 0;
}
