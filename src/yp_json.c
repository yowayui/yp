#define _POSIX_C_SOURCE 200809L
#include "yp_json.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *ptr;
    char *err_buf;
    size_t err_size;
} parser_ctx;

static void set_err(parser_ctx *ctx, const char *msg) {
    if (ctx->err_buf && ctx->err_size > 0) {
        snprintf(ctx->err_buf, ctx->err_size, "%s at: '%.20s'", msg, ctx->ptr);
    }
}

static void skip_ws(parser_ctx *ctx) {
    while (*ctx->ptr && (unsigned char)*ctx->ptr <= ' ') {
        ctx->ptr++;
    }
}

static yp_json_val *parse_value(parser_ctx *ctx);

static yp_json_val *alloc_val(yp_json_type type) {
    yp_json_val *v = calloc(1, sizeof(yp_json_val));
    if (v) v->type = type;
    return v;
}

static char *parse_string_raw(parser_ctx *ctx) {
    if (*ctx->ptr != '"') {
        set_err(ctx, "Expected '\"'");
        return NULL;
    }
    ctx->ptr++;

    size_t cap = 64;
    size_t len = 0;
    char *buf = malloc(cap);
    if (!buf) return NULL;

    while (*ctx->ptr) {
        char c = *ctx->ptr++;
        if (c == '"') {
            buf[len] = '\0';
            return buf;
        }
        if (c == '\\') {
            if (!*ctx->ptr) {
                set_err(ctx, "Unterminated escape");
                free(buf);
                return NULL;
            }
            char esc = *ctx->ptr++;
            switch (esc) {
                case '"':  c = '"'; break;
                case '\\': c = '\\'; break;
                case '/':  c = '/'; break;
                case 'b':  c = '\b'; break;
                case 'f':  c = '\f'; break;
                case 'n':  c = '\n'; break;
                case 'r':  c = '\r'; break;
                case 't':  c = '\t'; break;
                case 'u': {
                    // 4 hex digits; simplified UTF-8 encoding
                    unsigned int codepoint = 0;
                    for (int k = 0; k < 4 && *ctx->ptr; k++) {
                        char h = *ctx->ptr++;
                        codepoint <<= 4;
                        if (h >= '0' && h <= '9') codepoint |= (h - '0');
                        else if (h >= 'a' && h <= 'f') codepoint |= (h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') codepoint |= (h - 'A' + 10);
                    }
                    if (codepoint <= 0x7F) {
                        c = (char)codepoint;
                    } else if (codepoint <= 0x7FF) {
                        if (len + 2 >= cap) { cap *= 2; buf = realloc(buf, cap); }
                        buf[len++] = (char)(0xC0 | ((codepoint >> 6) & 0x1F));
                        c = (char)(0x80 | (codepoint & 0x3F));
                    } else {
                        if (len + 3 >= cap) { cap *= 2; buf = realloc(buf, cap); }
                        buf[len++] = (char)(0xE0 | ((codepoint >> 12) & 0x0F));
                        buf[len++] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
                        c = (char)(0x80 | (codepoint & 0x3F));
                    }
                    break;
                }
                default:
                    c = esc;
                    break;
            }
        }
        if (len + 2 >= cap) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (!nb) { free(buf); return NULL; }
            buf = nb;
        }
        buf[len++] = c;
    }

    set_err(ctx, "Unterminated string");
    free(buf);
    return NULL;
}

static yp_json_val *parse_object(parser_ctx *ctx) {
    ctx->ptr++; // skip '{'
    yp_json_val *obj = alloc_val(YP_JSON_OBJECT);
    if (!obj) return NULL;

    skip_ws(ctx);
    if (*ctx->ptr == '}') {
        ctx->ptr++;
        return obj;
    }

    while (*ctx->ptr) {
        skip_ws(ctx);
        if (*ctx->ptr != '"') {
            set_err(ctx, "Expected string key");
            yp_json_free(obj);
            return NULL;
        }
        char *key = parse_string_raw(ctx);
        if (!key) {
            yp_json_free(obj);
            return NULL;
        }
        skip_ws(ctx);
        if (*ctx->ptr != ':') {
            set_err(ctx, "Expected ':' after key");
            free(key);
            yp_json_free(obj);
            return NULL;
        }
        ctx->ptr++; // skip ':'
        skip_ws(ctx);

        yp_json_val *val = parse_value(ctx);
        if (!val) {
            free(key);
            yp_json_free(obj);
            return NULL;
        }

        if (obj->u.obj.count >= obj->u.obj.capacity) {
            size_t ncap = obj->u.obj.capacity ? obj->u.obj.capacity * 2 : 8;
            yp_json_member *nm = realloc(obj->u.obj.members, ncap * sizeof(yp_json_member));
            if (!nm) {
                free(key);
                yp_json_free(val);
                yp_json_free(obj);
                return NULL;
            }
            obj->u.obj.members = nm;
            obj->u.obj.capacity = ncap;
        }
        obj->u.obj.members[obj->u.obj.count].key = key;
        obj->u.obj.members[obj->u.obj.count].val = val;
        obj->u.obj.count++;

        skip_ws(ctx);
        if (*ctx->ptr == '}') {
            ctx->ptr++;
            return obj;
        }
        if (*ctx->ptr == ',') {
            ctx->ptr++;
        } else {
            set_err(ctx, "Expected ',' or '}' in object");
            yp_json_free(obj);
            return NULL;
        }
    }

    set_err(ctx, "Unterminated object");
    yp_json_free(obj);
    return NULL;
}

static yp_json_val *parse_array(parser_ctx *ctx) {
    ctx->ptr++; // skip '['
    yp_json_val *arr = alloc_val(YP_JSON_ARRAY);
    if (!arr) return NULL;

    skip_ws(ctx);
    if (*ctx->ptr == ']') {
        ctx->ptr++;
        return arr;
    }

    while (*ctx->ptr) {
        skip_ws(ctx);
        yp_json_val *val = parse_value(ctx);
        if (!val) {
            yp_json_free(arr);
            return NULL;
        }

        if (arr->u.arr.count >= arr->u.arr.capacity) {
            size_t ncap = arr->u.arr.capacity ? arr->u.arr.capacity * 2 : 8;
            yp_json_val **ni = realloc(arr->u.arr.items, ncap * sizeof(yp_json_val *));
            if (!ni) {
                yp_json_free(val);
                yp_json_free(arr);
                return NULL;
            }
            arr->u.arr.items = ni;
            arr->u.arr.capacity = ncap;
        }
        arr->u.arr.items[arr->u.arr.count++] = val;

        skip_ws(ctx);
        if (*ctx->ptr == ']') {
            ctx->ptr++;
            return arr;
        }
        if (*ctx->ptr == ',') {
            ctx->ptr++;
        } else {
            set_err(ctx, "Expected ',' or ']' in array");
            yp_json_free(arr);
            return NULL;
        }
    }

    set_err(ctx, "Unterminated array");
    yp_json_free(arr);
    return NULL;
}

static yp_json_val *parse_value(parser_ctx *ctx) {
    skip_ws(ctx);
    if (!*ctx->ptr) {
        set_err(ctx, "Unexpected EOF");
        return NULL;
    }

    char c = *ctx->ptr;
    if (c == '{') return parse_object(ctx);
    if (c == '[') return parse_array(ctx);
    if (c == '"') {
        char *s = parse_string_raw(ctx);
        if (!s) return NULL;
        yp_json_val *v = alloc_val(YP_JSON_STRING);
        if (v) v->u.str_val = s;
        else free(s);
        return v;
    }
    if (c == 't' && strncmp(ctx->ptr, "true", 4) == 0) {
        ctx->ptr += 4;
        yp_json_val *v = alloc_val(YP_JSON_BOOL);
        if (v) v->u.bool_val = true;
        return v;
    }
    if (c == 'f' && strncmp(ctx->ptr, "false", 5) == 0) {
        ctx->ptr += 5;
        yp_json_val *v = alloc_val(YP_JSON_BOOL);
        if (v) v->u.bool_val = false;
        return v;
    }
    if (c == 'n' && strncmp(ctx->ptr, "null", 4) == 0) {
        ctx->ptr += 4;
        return alloc_val(YP_JSON_NULL);
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        char *endptr = NULL;
        double num = strtod(ctx->ptr, &endptr);
        if (endptr == ctx->ptr) {
            set_err(ctx, "Invalid number");
            return NULL;
        }
        ctx->ptr = endptr;
        yp_json_val *v = alloc_val(YP_JSON_NUMBER);
        if (v) v->u.num_val = num;
        return v;
    }

    set_err(ctx, "Unexpected character");
    return NULL;
}

yp_json_val *yp_json_parse(const char *text, char *err_buf, size_t err_size) {
    if (!text) return NULL;
    parser_ctx ctx = { .ptr = text, .err_buf = err_buf, .err_size = err_size };
    if (err_buf && err_size > 0) err_buf[0] = '\0';
    return parse_value(&ctx);
}

void yp_json_free(yp_json_val *val) {
    if (!val) return;
    switch (val->type) {
        case YP_JSON_STRING:
            free(val->u.str_val);
            break;
        case YP_JSON_ARRAY:
            for (size_t i = 0; i < val->u.arr.count; i++) {
                yp_json_free(val->u.arr.items[i]);
            }
            free(val->u.arr.items);
            break;
        case YP_JSON_OBJECT:
            for (size_t i = 0; i < val->u.obj.count; i++) {
                free(val->u.obj.members[i].key);
                yp_json_free(val->u.obj.members[i].val);
            }
            free(val->u.obj.members);
            break;
        default:
            break;
    }
    free(val);
}

yp_json_val *yp_json_get(const yp_json_val *obj, const char *key) {
    if (!obj || obj->type != YP_JSON_OBJECT || !key) return NULL;
    for (size_t i = 0; i < obj->u.obj.count; i++) {
        if (strcmp(obj->u.obj.members[i].key, key) == 0) {
            return obj->u.obj.members[i].val;
        }
    }
    return NULL;
}

const char *yp_json_get_string(const yp_json_val *obj, const char *key, const char *fallback) {
    yp_json_val *v = yp_json_get(obj, key);
    if (!v || v->type != YP_JSON_STRING) return fallback;
    return v->u.str_val;
}

double yp_json_get_number(const yp_json_val *obj, const char *key, double fallback) {
    yp_json_val *v = yp_json_get(obj, key);
    if (!v || v->type != YP_JSON_NUMBER) return fallback;
    return v->u.num_val;
}

int64_t yp_json_get_int(const yp_json_val *obj, const char *key, int64_t fallback) {
    yp_json_val *v = yp_json_get(obj, key);
    if (!v || v->type != YP_JSON_NUMBER) return fallback;
    return (int64_t)v->u.num_val;
}

bool yp_json_get_bool(const yp_json_val *obj, const char *key, bool fallback) {
    yp_json_val *v = yp_json_get(obj, key);
    if (!v || v->type != YP_JSON_BOOL) return fallback;
    return v->u.bool_val;
}

size_t yp_json_array_len(const yp_json_val *arr) {
    if (!arr || arr->type != YP_JSON_ARRAY) return 0;
    return arr->u.arr.count;
}

yp_json_val *yp_json_array_get(const yp_json_val *arr, size_t idx) {
    if (!arr || arr->type != YP_JSON_ARRAY || idx >= arr->u.arr.count) return NULL;
    return arr->u.arr.items[idx];
}

yp_json_val *yp_json_new_object(void) {
    return alloc_val(YP_JSON_OBJECT);
}

yp_json_val *yp_json_new_array(void) {
    return alloc_val(YP_JSON_ARRAY);
}

yp_json_val *yp_json_new_string(const char *str) {
    yp_json_val *v = alloc_val(YP_JSON_STRING);
    if (v) v->u.str_val = str ? strdup(str) : strdup("");
    return v;
}

yp_json_val *yp_json_new_number(double num) {
    yp_json_val *v = alloc_val(YP_JSON_NUMBER);
    if (v) v->u.num_val = num;
    return v;
}

yp_json_val *yp_json_new_bool(bool val) {
    yp_json_val *v = alloc_val(YP_JSON_BOOL);
    if (v) v->u.bool_val = val;
    return v;
}

yp_json_val *yp_json_new_null(void) {
    return alloc_val(YP_JSON_NULL);
}

int yp_json_object_add(yp_json_val *obj, const char *key, yp_json_val *val) {
    if (!obj || obj->type != YP_JSON_OBJECT || !key || !val) return -1;
    if (obj->u.obj.count >= obj->u.obj.capacity) {
        size_t ncap = obj->u.obj.capacity ? obj->u.obj.capacity * 2 : 8;
        yp_json_member *nm = realloc(obj->u.obj.members, ncap * sizeof(yp_json_member));
        if (!nm) return -1;
        obj->u.obj.members = nm;
        obj->u.obj.capacity = ncap;
    }
    obj->u.obj.members[obj->u.obj.count].key = strdup(key);
    obj->u.obj.members[obj->u.obj.count].val = val;
    obj->u.obj.count++;
    return 0;
}

int yp_json_array_add(yp_json_val *arr, yp_json_val *val) {
    if (!arr || arr->type != YP_JSON_ARRAY || !val) return -1;
    if (arr->u.arr.count >= arr->u.arr.capacity) {
        size_t ncap = arr->u.arr.capacity ? arr->u.arr.capacity * 2 : 8;
        yp_json_val **ni = realloc(arr->u.arr.items, ncap * sizeof(yp_json_val *));
        if (!ni) return -1;
        arr->u.arr.items = ni;
        arr->u.arr.capacity = ncap;
    }
    arr->u.arr.items[arr->u.arr.count++] = val;
    return 0;
}

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
} str_builder;

static void sb_init(str_builder *sb) {
    sb->cap = 256;
    sb->len = 0;
    sb->buf = malloc(sb->cap);
    if (sb->buf) sb->buf[0] = '\0';
}

static void sb_append_str(str_builder *sb, const char *s) {
    if (!sb->buf || !s) return;
    size_t slen = strlen(s);
    while (sb->len + slen + 1 >= sb->cap) {
        sb->cap *= 2;
        char *nb = realloc(sb->buf, sb->cap);
        if (!nb) return;
        sb->buf = nb;
    }
    memcpy(sb->buf + sb->len, s, slen);
    sb->len += slen;
    sb->buf[sb->len] = '\0';
}

static void stringify_internal(const yp_json_val *val, str_builder *sb) {
    if (!val) {
        sb_append_str(sb, "null");
        return;
    }
    switch (val->type) {
        case YP_JSON_NULL:
            sb_append_str(sb, "null");
            break;
        case YP_JSON_BOOL:
            sb_append_str(sb, val->u.bool_val ? "true" : "false");
            break;
        case YP_JSON_NUMBER: {
            char num_buf[64];
            if ((double)(int64_t)val->u.num_val == val->u.num_val) {
                snprintf(num_buf, sizeof(num_buf), "%lld", (long long)val->u.num_val);
            } else {
                snprintf(num_buf, sizeof(num_buf), "%.6g", val->u.num_val);
            }
            sb_append_str(sb, num_buf);
            break;
        }
        case YP_JSON_STRING: {
            sb_append_str(sb, "\"");
            const char *p = val->u.str_val ? val->u.str_val : "";
            while (*p) {
                if (*p == '"') sb_append_str(sb, "\\\"");
                else if (*p == '\\') sb_append_str(sb, "\\\\");
                else if (*p == '\n') sb_append_str(sb, "\\n");
                else if (*p == '\r') sb_append_str(sb, "\\r");
                else if (*p == '\t') sb_append_str(sb, "\\t");
                else {
                    char cstr[2] = { *p, '\0' };
                    sb_append_str(sb, cstr);
                }
                p++;
            }
            sb_append_str(sb, "\"");
            break;
        }
        case YP_JSON_ARRAY: {
            sb_append_str(sb, "[");
            for (size_t i = 0; i < val->u.arr.count; i++) {
                if (i > 0) sb_append_str(sb, ", ");
                stringify_internal(val->u.arr.items[i], sb);
            }
            sb_append_str(sb, "]");
            break;
        }
        case YP_JSON_OBJECT: {
            sb_append_str(sb, "{");
            for (size_t i = 0; i < val->u.obj.count; i++) {
                if (i > 0) sb_append_str(sb, ", ");
                sb_append_str(sb, "\"");
                sb_append_str(sb, val->u.obj.members[i].key);
                sb_append_str(sb, "\": ");
                stringify_internal(val->u.obj.members[i].val, sb);
            }
            sb_append_str(sb, "}");
            break;
        }
    }
}

char *yp_json_stringify(const yp_json_val *val) {
    str_builder sb;
    sb_init(&sb);
    if (!sb.buf) return NULL;
    stringify_internal(val, &sb);
    return sb.buf;
}
