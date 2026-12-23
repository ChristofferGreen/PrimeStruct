#include "effects.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>

static int g_counter = 0;

static int helper_add1(int x) {
  return x + 1;
}

static int (*g_callback)(int) = helper_add1;

int pure_add(int a, int b) {
  return a + b;
}

unsigned int pure_crc32(const unsigned char *buf, unsigned long len) {
  unsigned int crc = 0xFFFFFFFFu;
  for (unsigned long i = 0; i < len; ++i) {
    crc ^= (unsigned int)buf[i];
    for (int bit = 0; bit < 8; ++bit) {
      unsigned int mask = -(crc & 1u);
      crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
  }
  return ~crc;
}

void *alloc_buf(int n) {
  return malloc((size_t)n);
}

static void *helper_alloc(int n) {
  return alloc_buf(n);
}

void *trans_alloc(int n) {
  return helper_alloc(n);
}

void global_bump(void) {
  g_counter += 1;
}

static void helper_bump(void) {
  global_bump();
}

void trans_global(void) {
  helper_bump();
}

int print_msg(const char *msg) {
  return puts(msg);
}

int err_msg(const char *msg) {
  return fputs(msg, stderr);
}

int write_file_byte(const char *path) {
  FILE *f = fopen(path, "wb");
  if (!f) {
    return -1;
  }
  unsigned char b = 42;
  size_t n = fwrite(&b, 1, 1, f);
  fclose(f);
  return (int)n;
}

int net_open_sock(void) {
  return socket(AF_INET, SOCK_STREAM, 0);
}

int indirect_call(int x) {
  return g_callback(x);
}

int inline_asm_op(int x) {
  __asm__ volatile("" : "+r"(x));
  return x;
}
