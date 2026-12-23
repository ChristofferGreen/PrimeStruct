/* Declarations for LLVM-IR static effect inference & verification tests. */
#ifndef PRIMEC_BINDGEN_EFFECTS_H
#define PRIMEC_BINDGEN_EFFECTS_H

#ifdef __cplusplus
extern "C" {
#endif

int pure_add(int a, int b);
unsigned int pure_crc32(const unsigned char *buf, unsigned long len);
void *alloc_buf(int n);
void *trans_alloc(int n);
void global_bump(void);
void trans_global(void);
int print_msg(const char *msg);
int err_msg(const char *msg);
int write_file_byte(const char *path);
int net_open_sock(void);
int indirect_call(int x);
int inline_asm_op(int x);
int opaque_ext(int x);

#ifdef __cplusplus
}
#endif

#endif
