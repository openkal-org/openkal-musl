/* The allocator's first reservation follows the memory this program may use
 * (`kal_memory_info'), an eighth of it within 32 MiB and 1 GiB.
 *
 * The machine is one of 2 GiB, stated by this program in the implementation's
 * place (mcpp.toml, `--wrap'), and what is reserved is read from
 * /proc/self/status, so this is a probe for Linux. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <openkal/memory.h>
#include "../../../tests/mtest_protocol.h"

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

int main(void)
{
	if (mtp_begin("arena")) return 0;
	setbuf(stdout, NULL);
	void* volatile block = malloc(64);
	memset(block, 1, 64);
	const long kib = mapped_kib();
	printf("   mapped: %ld KiB\n", kib);
	check(kib > 256 * 1024, "the first arena is an eighth of 2 GiB");
	check(kib > 0 && kib < 400 * 1024, "and no gibibyte is reserved");

	/* Memory beyond the first arena is still to be had. */
	void* volatile large = malloc(600u << 20);
	check(large != NULL, "a block larger than that arena");
	free(large);
	free(block);
	printf("-- failures: %d --\n", failures);
	return failures ? 1 : 0;
}
