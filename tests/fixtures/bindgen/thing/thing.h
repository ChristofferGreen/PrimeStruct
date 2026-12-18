/* A small C library with an opaque handle, the text of a pointer result and a free counter. */
#ifndef THING_H
#define THING_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct thing thing;

thing *thing_make(int n);
int thing_value(thing *t);
const char *thing_name(thing *t);
void thing_free(thing *t);
int thing_free_count(void);

#ifdef __cplusplus
}
#endif

#endif
