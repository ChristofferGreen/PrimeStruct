// A small C library for the foreign call tests: every scalar kind crosses the boundary once.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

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

#ifdef __cplusplus
}
#endif
