// A small C library for the foreign call tests: every scalar kind crosses the boundary once.
#pragma once

#include <stdbool.h>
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

#ifdef __cplusplus
}
#endif
