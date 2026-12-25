/* `dlopen' and its family in an ok image: one loader has the images of the process, and
 * the program asks it (openkal-image, oki.h). The image to place is the first argument, one
 * that has a C library of its own the second. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <link.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static int failures;
static void check(int held, const char* what)
{
	printf("%s %s\n", held ? "  ok  " : "  FAIL", what);
	if (!held) failures++;
}

static int doubled_by_host(int v) { return v * 10; }
static int closed;
static void on_close(void) { closed = 1; }

/* Exported, as a program's names are to what it opens. */
__attribute__((visibility("default"))) int of_the_program = 7;

struct seen { int objects; int plugin; unsigned long long came, went; };
static int count(struct dl_phdr_info* info, size_t size, void* data)
{
	(void)size;
	struct seen* s = data;
	s->objects++;
	if (info->dlpi_name && strstr(info->dlpi_name, "libplug")) s->plugin = 1;
	s->came = info->dlpi_adds;
	s->went = info->dlpi_subs;
	return 0;
}

static int (*visit)(int*);
static int ended;
static void* visitor(void* p) { return visit(&ended) ? p : 0; }

/* WHAT A THREAD HAS IN AN IMAGE WITH ANOTHER C LIBRARY IS GONE WHEN IT HAS BEEN JOINED
 * (0.32.0): that library is told of the end after ours, which released who waits. */
static void joined(const char* name)
{
	void* const h = dlopen(name, RTLD_NOW);
	if (!h) printf("  (dlerror: %s)\n", dlerror());
	visit = h ? (int (*)(int*))dlsym(h, "keeper_visit") : 0;
	check(visit != 0, "an image with a C library of its own is placed");
	if (!visit) return;
	int all = 1;
	for (int i = 1; i <= 20; i++) {
		pthread_t t;
		void* failed = 0;
		all = all && !pthread_create(&t, 0, visitor, &t) && !pthread_join(t, &failed) && !failed
		      && __atomic_load_n(&ended, __ATOMIC_ACQUIRE) == i;
	}
	check(all, "what a thread has there is destroyed when the thread has been joined");
	check(dlclose(h) == 0, "and the image is closed");
}

int main(int argc, char** argv)
{
	if (argc < 2) { puts("usage: image-dlopen <libplug.okso> [<libkeeper.okso>]"); return 2; }

	check(dlopen("no-such-image.okso", RTLD_NOW) == 0, "an image that is not there is not placed");
	const char* why = dlerror();
	check(why && strstr(why, "no-such-image"), "dlerror names it");

	void* h = dlopen(argv[1], RTLD_NOW);
	if (!h) printf("  (dlerror: %s)\n", dlerror());
	check(h != 0, "the image is placed");
	if (!h) { printf("-- failures: %d --\n", failures); return 1; }

	int (*twice)(int) = (int (*)(int))dlsym(h, "plug_twice");
	check(twice != 0, "dlsym finds an export");
	check(twice && twice(21) == 42, "the export is called and returns");
	int* ready = dlsym(h, "plug_ready");
	check(ready && *ready == 1, "the image's constructor ran when it was placed");
	check(dlsym(h, "plug_absent") == 0 && dlerror() != 0, "a name it does not export is reported");

	Dl_info info;
	check(dladdr((void*)twice, &info) && info.dli_fname && strstr(info.dli_fname, "libplug")
	      && info.dli_fbase != 0, "dladdr names the image an address is in");
	check(info.dli_sname && !strcmp(info.dli_sname, "plug_twice") && info.dli_saddr == (void*)twice,
	      "and the name that is there");
	check(dladdr((char*)&info, &(Dl_info){ 0 }) == 0, "an address in no image has none");

	struct seen s = { 0 };
	dl_iterate_phdr(count, &s);
	check(s.objects >= 2 && s.plugin, "dl_iterate_phdr reports this image and the placed one");

	void* const self = dlopen(0, RTLD_NOW);
	check(self && dlsym(self, "of_the_program") == &of_the_program, "the program is opened by no name");
	check(dlsym(RTLD_DEFAULT, "of_the_program") == &of_the_program, "and its names are found by default");
	check(dlsym(RTLD_DEFAULT, "plug_twice") == 0, "the placed image's are not");
	check(dlopen(argv[1], RTLD_NOW | RTLD_NOLOAD) == h, "the same file is the same image");
	void* const seen_by_all = dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL);
	check(seen_by_all == h && dlsym(RTLD_DEFAULT, "plug_twice") == (void*)twice, "opened for all, its names are found by default");
	check(dlclose(h) == 0 && dlclose(h) == 0 && !closed, "it stays while one holds it");

	int (*call)(int (*)(int), int) = (int (*)(int (*)(int), int))dlsym(h, "plug_call");
	check(call && call(doubled_by_host, 4) == 41, "the placed image calls back into this one");

	long (*say)(void) = (long (*)(void))dlsym(h, "plug_say");
	check(say && say() > 0, "the placed image's kal_* import is bound");

	void (**hook)(void) = dlsym(h, "plug_on_close");
	if (hook) *hook = on_close;
	check(dlclose(h) == 0 && closed, "dlclose runs its destructor");
	struct seen after = { 0 };
	dl_iterate_phdr(count, &after);
	check(!after.plugin && after.objects == s.objects - 1 && after.went == s.went + 1 && after.came == s.came,
	      "the image is no longer listed, and the list says that it changed");
	check(dlclose(h) != 0 && dlerror() != 0 && dlerror() == 0, "a handle that was closed is reported, once");
	check(dlopen(argv[1], RTLD_NOW | RTLD_NOLOAD) == 0, "and the image is not there to be opened again without its file");

	if (argc > 2) joined(argv[2]);

	printf("-- failures: %d --\n", failures);
	return failures ? 1 : 0;
}
