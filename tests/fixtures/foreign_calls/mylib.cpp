// The implementation of mylib.h, linked with --link-arg. It is compiled as C++ with C linkage, which is the same ABI
// a C compiler produces for these signatures.
#include "mylib.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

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

extern "C" Pair c_pair_make(int32_t a) {
  Pair pair;
  pair.a = a;
  pair.b = a * 2;
  return pair;
}
extern "C" int32_t c_pair_sum(Pair pair) {
  return pair.a + pair.b;
}
extern "C" Vec3 c_vec_make(double x) {
  Vec3 vec;
  vec.x = x;
  vec.y = x * 2.0;
  vec.z = x * 4.0;
  return vec;
}
extern "C" double c_vec_sum(Vec3 vec) {
  return vec.x + vec.y + vec.z;
}
extern "C" Tri c_tri_make(int32_t a) {
  Tri tri;
  tri.a = a;
  tri.b = a + 1;
  tri.c = a + 2;
  return tri;
}
extern "C" int32_t c_tri_sum(int32_t first, Tri tri, int32_t last) {
  return first + tri.a * 100 + tri.b * 10 + tri.c + last;
}
extern "C" Big c_big_make(int64_t a) {
  Big big;
  big.a = a;
  big.b = a * 3;
  big.c = a * 5;
  return big;
}
extern "C" int64_t c_big_sum(Big big) {
  return big.a + big.b + big.c;
}
extern "C" Half2 c_half2_make(float x) {
  Half2 value;
  value.x = x;
  value.y = x + 1.0f;
  return value;
}
extern "C" float c_half2_sum(Half2 value) {
  return value.x + value.y;
}
extern "C" int32_t c_strlen(const char *text) {
  return text == nullptr ? -1 : static_cast<int32_t>(std::strlen(text));
}
extern "C" int32_t c_strlen_opt(const char *text) {
  return c_strlen(text);
}
extern "C" int32_t c_sum_bytes(const uint8_t *data, size_t count) {
  int32_t total = 0;
  for (size_t i = 0; i < count; ++i) {
    total += data[i];
  }
  return total;
}
extern "C" int32_t c_fill_bytes(int32_t count, uint8_t *data, int32_t value) {
  for (int32_t i = 0; i < count; ++i) {
    data[i] = static_cast<uint8_t>(value + i);
  }
  return count;
}
static int32_t c_text_frees = 0;
extern "C" char *c_make_text(int32_t count) {
  char *text = static_cast<char *>(malloc(static_cast<size_t>(count) + 1));
  for (int32_t i = 0; i < count; ++i) {
    text[i] = static_cast<char>('a' + i);
  }
  text[count] = 0;
  return text;
}
extern "C" void c_free_text(char *text) {
  ++c_text_frees;
  free(text);
}
extern "C" int32_t c_text_free_count() {
  return c_text_frees;
}
extern "C" int32_t c_apply(int32_t (*callback)(int32_t, int32_t), int32_t a, int32_t b) {
  return callback(a, b);
}
extern "C" double c_apply_f64(double (*callback)(double, double), double a, double b) {
  return callback(a, b);
}
extern "C" float c_apply_f32(float (*callback)(float, float), float a, float b) {
  return callback(a, b);
}
extern "C" double
c_apply_mixed(double (*callback)(int32_t, double, float), int32_t a, double b, float d) {
  return callback(a, b, d);
}
extern "C" int32_t c_fold(int32_t (*callback)(int32_t, int32_t), int32_t count) {
  int32_t acc = 0;
  for (int32_t i = 1; i <= count; ++i) {
    acc = callback(acc, i);
  }
  return acc;
}
extern "C" int32_t c_visit(void (*callback)(int32_t, void *), int32_t count, void *state) {
  for (int32_t i = 0; i < count; ++i) {
    callback(i, state);
  }
  return count;
}
extern "C" void *c_make_counter(void) {
  return calloc(1, sizeof(int32_t));
}
extern "C" void c_free_counter(void *counter) {
  free(counter);
}
extern "C" int32_t c_rendezvous(int32_t timeout_ms) {
  static std::atomic<int32_t> inside{0};
  static std::atomic<bool> met{false};
  if (inside.fetch_add(1) + 1 >= 2) {
    met.store(true);
  }
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  while (!met.load() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  inside.fetch_sub(1);
  return met.load() ? 1 : 0;
}
