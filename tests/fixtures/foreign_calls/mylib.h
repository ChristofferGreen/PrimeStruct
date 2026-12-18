// A small C library for the foreign call tests: every scalar kind crosses the boundary once.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Point {
  uint8_t tag;
  int32_t x;
  double w;
} Point;

int32_t c_add(int32_t a, int32_t b);
int64_t c_widen(int64_t value);
uint8_t c_low(uint32_t value);
int8_t c_neg8(int8_t value);
int16_t c_neg16(int16_t value);
uint16_t c_next16(uint16_t value);
uint32_t c_next32(uint32_t value);
uint64_t c_twice(uint64_t value);
float c_half(float value);
double c_scale(double value, double factor);
bool c_not(bool value);
int32_t c_zero(void);
int32_t c_strlen(const char *text);
void *c_make_counter(void);
void c_free_counter(void *counter);
int32_t c_apply(int32_t (*callback)(int32_t, int32_t), int32_t a, int32_t b);
double c_apply_f64(double (*callback)(double, double), double a, double b);
float c_apply_f32(float (*callback)(float, float), float a, float b);
double c_apply_mixed(double (*callback)(int32_t, double, float), int32_t a, double b, float d);
int32_t c_fold(int32_t (*callback)(int32_t, int32_t), int32_t count);
int32_t c_visit(void (*callback)(int32_t, void *), int32_t count, void *state);
char *c_make_text(int32_t count);
void c_free_text(char *text);
int32_t c_text_free_count();
int32_t c_sum_bytes(const uint8_t *data, size_t count);
int32_t c_fill_bytes(int32_t count, uint8_t *data, int32_t value);
int32_t c_strlen_opt(const char *text);
void c_note(int32_t value);
void c_fill(Point *out);
int32_t c_sum(const Point *point);
void *c_open(void);
void *c_static_point(void);
int32_t c_point_x(const Point *point);
void c_poke_x(Point *point, int32_t value);
int32_t c_read(void *handle);
int32_t c_get(void **out);
void c_bump(int32_t *counter);
Point c_make_point(int32_t x);
int32_t c_point_total(Point point, int32_t extra);

typedef struct Segment {
  Point from;
  Point to;
  int32_t id;
} Segment;

Segment c_make_segment(int32_t id);
int32_t c_segment_total(Segment segment);
void c_fill_segment(Segment *out);

typedef struct Pair {
  int32_t a;
  int32_t b;
} Pair;
typedef struct Vec3 {
  double x;
  double y;
  double z;
} Vec3;
typedef struct Tri {
  int32_t a;
  int32_t b;
  int32_t c;
} Tri;
typedef struct Big {
  int64_t a;
  int64_t b;
  int64_t c;
} Big;
typedef struct Half2 {
  float x;
  float y;
} Half2;

Pair c_pair_make(int32_t a);
int32_t c_pair_sum(Pair pair);
Vec3 c_vec_make(double x);
double c_vec_sum(Vec3 vec);
Tri c_tri_make(int32_t a);
int32_t c_tri_sum(int32_t first, Tri tri, int32_t last);
Big c_big_make(int64_t a);
int64_t c_big_sum(Big big);
Half2 c_half2_make(float x);
float c_half2_sum(Half2 value);

// Waits up to `timeout_ms` for a second thread to be inside this function at the same time: 1 when two were, else 0.
int32_t c_rendezvous(int32_t timeout_ms);

#ifdef __cplusplus
}
#endif
