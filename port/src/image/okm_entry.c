/* The entry of a program that is an ok image (SPEC 12.2), and nothing else: what it
 * hands its `main' to is the run-time's (okm_run_time.c), which may be in the program
 * or in an image of its own that is newer than the program. */
int main(int, char**, char**);
int okrt_main(int (*program)(int, char**, char**));

/* No stack guard: the library may come up here, and the guard with it. */
__attribute__((__no_stack_protector__)) int ok_main(void) { return okrt_main(main); }
