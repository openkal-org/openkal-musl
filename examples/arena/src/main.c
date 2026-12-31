/* The allocator's first arena follows the memory a program can have in all
 * (`kal_memory_info'): up to 4 GiB a sixteenth of it, at least 32 MiB and at
 * most 256 MiB; above that, and where it is not told, a gibibyte.
 *
 * The size is asked of the library for several machines, and then measured on
 * one of 2 GiB, stated by this program in the implementation's place (mcpp.toml,
 * `--wrap'); what is reserved is read from /proc/self/status, so this is a probe
 * for Linux. */
#define _GNU_SOURCE
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <openkal/memory.h>
#include "../../../tests/mtest_protocol.h"

long __okm_arena_kib(int told, unsigned long long total);   /* port/src/mimalloc */

int __wrap_kal_memory_info(struct kal_memory_status* out);
int __wrap_kal_memory_info(struct kal_memory_status* out)
{
	out->present = KAL_MSTATUS_TOTAL | KAL_MSTATUS_AVAILABLE;
	out->total_bytes = out->available_bytes = 2ull << 30;
	return kal_ok;
}

static long mapped_kib(void)
{
	FILE* f = fopen("/proc/self/status", "r");
	char line[256];
	long kib = -1;
	while (f && fgets(line, sizeof line, f))
		if (!strncmp(line, "VmSize:", 7)) kib = atol(line + 7);
	if (f) fclose(f);
	return kib;
}

static int failures = 0;
static void check(int ok, const char* what)
{
	mtp_observe(what, ok);
	if (!ok) { printf("FAIL: %s\n", what); failures++; }
	else printf("ok: %s\n", what);
}

#define MiB(n) ((unsigned long long)(n) << 20)
#define GiB(n) ((unsigned long long)(n) << 30)

static void sizes(void)
{
	static const struct { int told; unsigned long long total; long mib; const char* what; } asked[] = {
		{ 0, 0,               1024, "not told: a gibibyte" },
		{ 1, GiB(64),         1024, "64 GiB: a gibibyte" },
		{ 1, GiB(4) + 1,      1024, "more than 4 GiB: a gibibyte" },
		{ 1, GiB(4),           256, "4 GiB: 256 MiB" },
		{ 1, MiB(3900),        224, "3900 MiB: a sixteenth in units of 32 MiB" },
		{ 1, GiB(2),           128, "2 GiB: 128 MiB" },
		{ 1, GiB(1),            64, "1 GiB: 64 MiB" },
		{ 1, MiB(512),          32, "512 MiB: 32 MiB" },
		{ 1, MiB(128),          32, "128 MiB: no less than 32 MiB" },
		{ 1, 0,                 32, "none: no less than 32 MiB" },
	};
	for (unsigned i = 0; i < sizeof asked / sizeof asked[0]; i++)
		check(__okm_arena_kib(asked[i].told, asked[i].total) == asked[i].mib * 1024, asked[i].what);
}

int main(int argc, char** argv)
{
	setbuf(stdout, NULL);
	void* volatile block = malloc(64);
	memset(block, 1, 64);
	const long kib = mapped_kib();
	/* This program again, started with a size a person states. */
	if (argc > 1 && !strcmp(argv[1], "--stated")) return kib > 600 * 1024 ? 0 : 1;

	if (mtp_begin("arena")) return 0;
	sizes();
	printf("   mapped: %ld KiB\n", kib);
	check(kib > 128 * 1024, "the first arena is a sixteenth of 2 GiB");
	check(kib > 0 && kib < 256 * 1024, "and no eighth of it, and no gibibyte");

	/* Memory beyond the first arena is still to be had. */
	void* volatile large = malloc(600u << 20);
	check(large != NULL, "a block larger than that arena");
	free(large);
	free(block);

	setenv("MIMALLOC_ARENA_RESERVE", "600MiB", 1);
	char* again[] = { argv[0], (char*)"--stated", NULL };
	pid_t child;
	int status = -1;
	const int started = posix_spawn(&child, argv[0], 0, 0, again, environ) == 0
	                    && waitpid(child, &status, 0) == child;
	check(started && WIFEXITED(status) && WEXITSTATUS(status) == 0,
	      "what MIMALLOC_ARENA_RESERVE states is kept");
	printf("-- failures: %d --\n", failures);
	return failures ? 1 : 0;
}
