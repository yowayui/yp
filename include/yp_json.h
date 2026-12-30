#ifndef YP_JSON_H
#define YP_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    YP_JSON_NULL = 0,
    YP_JSON_BOOL,
    YP_JSON_NUMBER,
    YP_JSON_STRING,
    YP_JSON_ARRAY,
    YP_JSON_OBJECT
} yp_json_type;

typedef struct yp_json_val yp_json_val;

typedef struct {
    char *key;
    yp_json_val *val;
} yp_json_member;

struct yp_json_val {
    yp_json_type type;
    union {
        bool bool_val;
        double num_val;
        char *str_val;
        struct {
            yp_json_val **items;
            size_t count;
            size_t capacity;
        } arr;
        struct {
            yp_json_member *members;
            size_t count;
            size_t capacity;
        } obj;
    } u;
};

yp_json_val *yp_json_parse(const char *text, char *err_buf, size_t err_size);
void yp_json_free(yp_json_val *val);

yp_json_val *yp_json_get(const yp_json_val *obj, const char *key);
const char *yp_json_get_string(const yp_json_val *obj, const char *key, const char *fallback);
double yp_json_get_number(const yp_json_val *obj, const char *key, double fallback);
int64_t yp_json_get_int(const yp_json_val *obj, const char *key, int64_t fallback);
bool yp_json_get_bool(const yp_json_val *obj, const char *key, bool fallback);

size_t yp_json_array_len(const yp_json_val *arr);
yp_json_val *yp_json_array_get(const yp_json_val *arr, size_t idx);

yp_json_val *yp_json_new_object(void);
yp_json_val *yp_json_new_array(void);
yp_json_val *yp_json_new_string(const char *str);
yp_json_val *yp_json_new_number(double num);
yp_json_val *yp_json_new_bool(bool val);
yp_json_val *yp_json_new_null(void);

int yp_json_object_add(yp_json_val *obj, const char *key, yp_json_val *val);
int yp_json_array_add(yp_json_val *arr, yp_json_val *val);

char *yp_json_stringify(const yp_json_val *val);

#endif /* YP_JSON_H */
