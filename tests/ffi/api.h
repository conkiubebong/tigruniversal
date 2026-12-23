/* Declarations shared by the guest and the native oracle library. */
#include <stdint.h>
struct point { int32_t x, y; };
struct pair { float a, b; };
struct vec { double x, y; };
struct record { int64_t id; double weight; int32_t flags; };

int32_t fx_add(int32_t, int32_t);
int64_t fx_sum10(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
int64_t fx_narrow(int8_t, uint8_t, int16_t, uint32_t);
uint64_t fx_fbits(double, int32_t, double, double, double, double);
void fx_fill(uint8_t *, int32_t, int32_t);
uint64_t fx_checksum(const uint8_t *, uint64_t);
void fx_upper(char *, int32_t);
int32_t fx_strlen(const char *);
void *fx_counter_new(int64_t);
int64_t fx_counter_next(void *);
void fx_counter_free(void *);
int64_t fx_point_dot(struct point, struct point);
struct point fx_point_make(int32_t, int32_t);
struct pair fx_pair_swap(struct pair);
struct vec fx_vec_swap(struct vec);
struct record fx_record_next(struct record, int32_t);
int64_t fx_apply(int32_t (*)(int32_t, int32_t), int32_t, int32_t);
int64_t fx_spread(int64_t (*)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t), int64_t);
int32_t fx_visit(const int32_t *, int32_t, int32_t (*)(int32_t));
uint64_t fx_max_index(const void *, uint64_t, uint64_t, int32_t (*)(const void *, const void *));
void qsort(void *, unsigned long, unsigned long, int (*)(const void *, const void *));
double pow(double, double);
double ldexp(double, int);
float sqrtf(float);
float powf(float, float);
