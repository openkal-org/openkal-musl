/* The seam runs above the host C library. Load its headers before the port's
 * private syscall declarations: Darwin also has a syscall_arg_t, with a
 * different type. Only the port's private name is renamed in this test. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
/* The two calls of the C library the seam makes, answered by the test. */
#define stat(name, st) okm_test_stat(name, st)
#define getcwd(out, cap) okm_test_getcwd(out, cap)
int okm_test_stat(const char *name, struct stat *st);
char *okm_test_getcwd(char *out, size_t cap);
#define syscall_arg_t okm_realpath_test_syscall_arg_t
#include "okm.h"
#undef syscall_arg_t
