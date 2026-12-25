/* A thread that calls this has a value here until it ends. Its C library is this
 * image's own and did not start the thread: the loader tells it of the end. */
#include <pthread.h>
#include <time.h>

static pthread_key_t key;
static pthread_once_t made = PTHREAD_ONCE_INIT;

/* It takes its time, so that who does not wait for it is seen. */
static void gone(void* ended)
{
	nanosleep(&(struct timespec){ 0, 3000000 }, 0);
	__atomic_add_fetch((int*)ended, 1, __ATOMIC_RELEASE);
}
static void make(void) { pthread_key_create(&key, gone); }

__attribute__((visibility("default"))) int keeper_visit(int* ended)
{
	pthread_once(&made, make);
	return pthread_setspecific(key, ended);
}
