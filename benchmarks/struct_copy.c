#include <stdint.h>
#include <stdio.h>

typedef struct {
  uint64_t a, b;
} Pair;
typedef struct {
  uint64_t a, b, c;
} Trio;
typedef struct {
  uint64_t a, b, c, d;
} Quad;
typedef struct {
  uint64_t a, b, c, d, e, f;
} Hexad;

int main(void) {
  uint64_t sum = 0;
  Pair pairs[2] = {{1, 2}, {3, 4}};
  Trio trios[2] = {{1, 2, 3}, {4, 5, 6}};
  Quad quads[2] = {{1, 2, 3, 4}, {5, 6, 7, 8}};
  Hexad hexads[2] = {{1, 2, 3, 4, 5, 6}, {7, 8, 9, 10, 11, 12}};
  for (uint64_t i = 0; i < 500000; ++i) {
    Pair pairCopy = pairs[0];
    Trio trioCopy = trios[0];
    Quad quadCopy = quads[0];
    Hexad hexadCopy = hexads[0];
    pairCopy.a = pairCopy.a + pairCopy.b + i;
    trioCopy.b = trioCopy.a + trioCopy.c + i;
    quadCopy.c = quadCopy.b + quadCopy.d + i;
    hexadCopy.f = hexadCopy.a + hexadCopy.e + i;
    pairs[0] = pairs[1];
    trios[0] = trios[1];
    quads[0] = quads[1];
    hexads[0] = hexads[1];
    pairs[1] = pairCopy;
    trios[1] = trioCopy;
    quads[1] = quadCopy;
    hexads[1] = hexadCopy;
    sum = sum + pairs[1].a + trios[1].b + quads[1].c + hexads[1].f;
  }
  printf("%llu\n", (unsigned long long)sum);
  return 0;
}
