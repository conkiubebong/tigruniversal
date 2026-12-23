/* Native Linux implementation of the fixture functions (the oracle for fixture_lib.tg). */
#include <stdlib.h>
#include <string.h>
#include "api.h"

int32_t fx_add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
int64_t fx_sum10(int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int64_t g, int64_t h, int64_t i, int64_t j) {
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i + 10 * j;
}
int64_t fx_narrow(int8_t a, uint8_t b, int16_t c, uint32_t d) {
    return (int64_t)a * 1000000 + (int64_t)b * 10000 + (int64_t)c * 7 + (int64_t)d;
}
static int64_t raw(double v) { int64_t u; memcpy(&u, &v, 8); return u; }
/* Floor division, as the Tigr twin does. */
static int64_t fl(int64_t a, int64_t b) { return a / b - (a % b < 0); }
uint64_t fx_fbits(double a, int32_t n, double b, double c, double d, double e) {
    return (uint64_t)(raw(a) ^ (int64_t)n ^ fl(raw(b), 3) ^ fl(raw(c), 5) ^ fl(raw(d), 7) ^ fl(raw(e), 11));
}
void fx_fill(uint8_t *out, int32_t n, int32_t seed) {
    for (int32_t i = 0; i < n; i++) out[i] = (uint8_t)(seed + 3 * i);
}
uint64_t fx_checksum(const uint8_t *data, uint64_t n) {
    uint64_t total = 0;
    for (uint64_t i = 0; i < n; i++) total = total * 31 % 1000000007 + data[i];
    return total;
}
void fx_upper(char *text, int32_t n) {
    for (int32_t i = 0; i < n; i++)
        if (text[i] >= 'a' && text[i] <= 'z') text[i] -= 32;
}
int32_t fx_strlen(const char *text) { return (int32_t)strlen(text); }
void *fx_counter_new(int64_t start) { int64_t *p = malloc(8); *p = start; return p; }
int64_t fx_counter_next(void *p) { return ++*(int64_t *)p; }
void fx_counter_free(void *p) { free(p); }
int64_t fx_point_dot(struct point a, struct point b) { return (int64_t)a.x * b.x + (int64_t)a.y * b.y; }
struct point fx_point_make(int32_t x, int32_t y) { struct point p = {x + 1, y - 1}; return p; }
struct pair fx_pair_swap(struct pair v) { struct pair r = {v.b, v.a}; return r; }
struct vec fx_vec_swap(struct vec v) { struct vec r = {v.y, v.x}; return r; }
struct record fx_record_next(struct record v, int32_t step) {
    struct record r = {v.id + step, v.weight, v.flags ^ 255};
    return r;
}
int64_t fx_apply(int32_t (*fn)(int32_t, int32_t), int32_t a, int32_t b) {
    int32_t x = fn(a, b);
    return (int64_t)x * 1000 + fn(b, a);
}
int64_t fx_spread(int64_t (*fn)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t), int64_t b) {
    return fn(b, b + 1, b + 2, b + 3, b + 4, b + 5);
}
int32_t fx_visit(const int32_t *data, int32_t n, int32_t (*fn)(int32_t)) {
    int32_t total = 0;
    for (int32_t i = 0; i < n; i++) total += fn(data[i]);
    return total;
}
uint64_t fx_max_index(const void *data, uint64_t n, uint64_t size, int32_t (*cmp)(const void *, const void *)) {
    const char *d = data;
    uint64_t best = 0;
    for (uint64_t i = 1; i < n; i++)
        if (cmp(d + i * size, d + best * size) > 0) best = i;
    return best;
}
