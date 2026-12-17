// The implementation of mylib.h, linked with --link-arg. It is compiled as C++ with C linkage, which is the same ABI
// a C compiler produces for these signatures.
#include "mylib.h"

#include <cstdio>

extern "C" {

int32_t c_add(int32_t a, int32_t b) {
  return a + b;
}
int64_t c_widen(int64_t value) {
  return value * 3;
}
uint8_t c_low(uint32_t value) {
  return static_cast<uint8_t>(value & 0xFFu);
}
int8_t c_neg8(int8_t value) {
  return static_cast<int8_t>(-value);
}
int16_t c_neg16(int16_t value) {
  return static_cast<int16_t>(-value);
}
uint16_t c_next16(uint16_t value) {
  return static_cast<uint16_t>(value + 1u);
}
uint32_t c_next32(uint32_t value) {
  return value + 1u;
}
uint64_t c_twice(uint64_t value) {
  return value * 2u;
}
float c_half(float value) {
  return value / 2.0f;
}
double c_scale(double value, double factor) {
  return value * factor;
}
bool c_not(bool value) {
  return !value;
}
int32_t c_zero(void) {
  return 0;
}
void c_note(int32_t value) {
  std::printf("note %d\n", static_cast<int>(value));
}

void c_fill(Point *out) {
  out->tag = 7;
  out->x = -5;
  out->w = 2.5;
}
int32_t c_sum(const Point *point) {
  return static_cast<int32_t>(point->tag) + point->x;
}
static int32_t openedValue = 99;
void *c_open(void) {
  return &openedValue;
}
int32_t c_read(void *handle) {
  return *static_cast<int32_t *>(handle);
}
int32_t c_get(void **out) {
  *out = &openedValue;
  return 5;
}
void c_bump(int32_t *counter) {
  *counter += 1;
}
static Point staticPoint = {3, -9, 0.25};
void *c_static_point(void) {
  return &staticPoint;
}
int32_t c_point_x(const Point *point) {
  return point->x;
}
void c_poke_x(Point *point, int32_t value) {
  point->x = value;
}
}

extern "C" Point c_make_point(int32_t x) {
  Point point;
  point.tag = 3;
  point.x = x;
  point.w = 1.5;
  return point;
}

extern "C" int32_t c_point_total(Point point, int32_t extra) {
  return static_cast<int32_t>(point.tag) + point.x + static_cast<int32_t>(point.w * 2.0) + extra;
}

extern "C" Segment c_make_segment(int32_t id) {
  Segment segment;
  segment.from = c_make_point(id);
  segment.to = c_make_point(id + 1);
  segment.id = id;
  return segment;
}

extern "C" int32_t c_segment_total(Segment segment) {
  return c_point_total(segment.from, 0) + c_point_total(segment.to, 0) + segment.id;
}

extern "C" void c_fill_segment(Segment *out) {
  out->from = c_make_point(10);
  out->to = c_make_point(20);
  out->id = 5;
}
