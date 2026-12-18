#include "thing.h"

#include <cstdlib>

struct thing {
  int n;
};

static int freed = 0;

extern "C" {
thing *thing_make(int n) {
  thing *t = static_cast<thing *>(std::malloc(sizeof(thing)));
  t->n = n;
  return t;
}
int thing_value(thing *t) { return t->n; }
const char *thing_name(thing *) { return "thing"; }
void thing_free(thing *t) {
  std::free(t);
  ++freed;
}
int thing_free_count(void) { return freed; }
}
