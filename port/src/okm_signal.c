/* Signals (0.32.4).
 *
 * openkal delivers none. What it offers is
 * a word that counts the requests to end the program
 * (`kal_process_stop_requested'), the end of a program it started and a clock,
 * and beside them there are the signals a program causes itself. So the dispositions and
 * the masks are kept here, and a handler runs where this library is entered: at
 * a system call, and inside a wait, which is made in steps of at most fifty
 * milliseconds while something can arrive. In a program that computes and makes no
 * call it runs where openkal runs a function in another context (`reach_first', 0.32.6). A program that installs nothing and
 * waits for nothing of this kind runs none of it. docs/design.md states what a
 * program gets and what it does not.
 *
 * A HANDLER MAY LEAVE BY siglongjmp. None is called while a lock of this library
 * is held or with a state half made. */
#define _GNU_SOURCE
#include "okm.h"
#include "okm_opt.h"
#include "okm_stat.h"

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <ucontext.h>
#include <okm_image.h>
#include "ksigaction.h"
#include "pthread_impl.h"

#include <openkal/process.h>
#include <openkal/task.h>
#include <openkal/time.h>

extern __typeof(kal_process_stop_requested)   kal_process_stop_requested   __attribute__((__weak__));
extern __typeof(kal_process_end_as_requested) kal_process_end_as_requested __attribute__((__weak__));

typedef unsigned long long u64;               /* as `struct pthread' holds the sets */

#define BIT(s)      (1ull << ((s) - 1))
#define UNBLOCKABLE (BIT(SIGKILL) | BIT(SIGSTOP))
#define REQUESTS    (BIT(SIGINT) | BIT(SIGTERM) | BIT(SIGHUP))
#define HANDLER(h)  ((h) > (uintptr_t)1)     /* neither SIG_DFL nor SIG_IGN */

struct disposition {
	uintptr_t handler;
	unsigned long flags;
	u64 mask;
	uintptr_t restorer;
};

/* SIGPIPE begins ignored: openkal reports a write to a closed far end and does
 * not end the program. */
static struct disposition g_act[_NSIG] = { [SIGPIPE] = { .handler = 1 } };
static volatile kal_u32 g_act_lock;

static u64 g_pending __attribute__((__aligned__(8)));   /* for the program as a whole */
static u64 g_asked __attribute__((__aligned__(8)));     /* what a request was taken for */
static u64 g_awaited __attribute__((__aligned__(8)));   /* what a sigwait waits for */
static int g_code[_NSIG];
static int g_child_pid, g_child_status;
static const kal_u32* g_stop;                /* openkal's word, once requests are taken over */
static kal_u32 g_seen;
static int g_standing;                       /* execve: this image waits for the one it became */
static int g_copied;                         /* a copy whose original was asked before it was made */

/* THE FIRST CONTEXT, AND WHETHER ITS OWN CODE RUNS: the program's, and not a call of this library's. It says so itself as a
 * call begins and ends, from when something can arrive on; so 0 is also `not said yet'. */
static kal_uintptr g_first_is;
static volatile int g_outside;

/* Nonzero once something may have to be delivered; the dispatcher looks no further while it is zero. */
volatile int __okm_sig_live;

static u64 load64(const u64* p) { return __atomic_load_n(p, __ATOMIC_ACQUIRE); }
static void set_bits(u64* p, u64 b) { __atomic_fetch_or(p, b, __ATOMIC_ACQ_REL); }
static int take_bit(u64* p, u64 b) { return (__atomic_fetch_and(p, ~b, __ATOMIC_ACQ_REL) & b) != 0; }

/* The calling context's record, or null before it has one (a context that is ending). */
static pthread_t current(void)
{
	const uintptr_t tp = __okm_held_tp();
	if (!tp) return 0;
#ifdef TLS_ABOVE_TP
	return (pthread_t)(tp - sizeof(struct pthread) - TP_OFFSET);
#else
	return (pthread_t)tp;
#endif
}

/* What the first context blocks; nothing in another program's process, which has none. */
static u64 first_blocked(void)
{
	return __okm_lent() ? 0 : __okm_first->okm_blocked;
}

static uintptr_t handler_of(int sig)
{
	return __atomic_load_n(&g_act[sig].handler, __ATOMIC_ACQUIRE);
}

static void pend_program(int sig, int code)
{
	g_code[sig] = code;
	set_bits(&g_pending, BIT(sig));
	__okm_sig_live = 1;
}

/* --- the alarm ------------------------------------------------------------- */

/* `alarm' and `setitimer(ITIMER_REAL)': a deadline on the monotonic clock, looked at where
 * the requests are, and at no time while there is none. A context of its own ends the
 * program where the deadline passes and SIGALRM is SIG_DFL, also while it calls nothing. */
static u64 g_alarm_at __attribute__((__aligned__(8)));      /* ns; 0: none */
static u64 g_alarm_every __attribute__((__aligned__(8)));   /* ns; 0: once */
static volatile kal_u32 g_alarm_word;                       /* changes when the deadline does */
static int g_timer_runs;

static void alarm_changed(void)
{
	kal_uintptr woken = 0;
	__atomic_add_fetch(&g_alarm_word, 1, __ATOMIC_ACQ_REL);
	if (g_timer_runs) okm_task_wake(&g_alarm_word, 1, &woken);
}

/* A deadline that has passed pends SIGALRM, and an interval sets the next one. */
static void alarm_due(void)
{
	u64 at = load64(&g_alarm_at);
	if (!at) return;
	const u64 now = kal_time_monotonic();
	if (now < at) return;
	const u64 every = load64(&g_alarm_every);
	const u64 next = every ? at + ((now - at) / every + 1) * every : 0;
	if (handler_of(SIGALRM) != (uintptr_t)SIG_IGN) pend_program(SIGALRM, SI_KERNEL);
	if (__atomic_compare_exchange_n(&g_alarm_at, &at, next, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
		alarm_changed();
}

static void reach_first(int sig);

static void timer(void* arg)
{
	(void)arg;
	for (;;) {
		const kal_u32 seen = __atomic_load_n(&g_alarm_word, __ATOMIC_ACQUIRE);
		const u64 at = load64(&g_alarm_at);
		kal_u64 bound = 0;
		if (at) {
			const u64 now = kal_time_monotonic();
			if (now < at) bound = at - now;
			else if (handler_of(SIGALRM) == (uintptr_t)SIG_DFL && !(first_blocked() & BIT(SIGALRM)))
				kal_exit(128 + SIGALRM);
			else { alarm_due(); reach_first(SIGALRM); continue; }    /* pending now, and the next deadline set */
		}
		if (okm_task_wait(&g_alarm_word, seen, bound) == kal_err_not_supported) return;
	}
}

/* Seconds and microseconds, of the interval and of what is left, as the calls state them. */
static void alarm_report(long* out, u64 now)
{
	const u64 at = load64(&g_alarm_at), every = load64(&g_alarm_every);
	const u64 left = !at ? 0 : at > now ? (at - now + 999) / 1000 : 1;   /* us */
	out[0] = (long)(every / 1000000000u);
	out[1] = (long)(every % 1000000000u / 1000u);
	out[2] = (long)(left / 1000000u);
	out[3] = (long)(left % 1000000u);
}

/* A time of the call's as nanoseconds; 0 where it is not one. */
static int alarm_time(const long* t, u64* ns)
{
	if (t[0] < 0 || t[1] < 0 || t[1] >= 1000000) return 0;
	const u64 s = (u64)t[0] < 1000000000u ? (u64)t[0] : 1000000000u;   /* thirty years */
	*ns = s * 1000000000u + (u64)t[1] * 1000u;
	return 1;
}

static void observe(void);

/* `value' and `old' are the four words of `struct itimerval' as the system call has them. No
 * ITIMER_VIRTUAL or ITIMER_PROF: openkal tells no processor time as it passes. */
long __okm_sig_timer(int which, const long* value, long* old)
{
	if (which == ITIMER_VIRTUAL || which == ITIMER_PROF) return -ENOSYS;
	if (which != ITIMER_REAL) return -EINVAL;
	/* The default would end a program of the system this image is a library in. */
	if (__okm_lent()) return -ENOSYS;
	u64 every = 0, first = 0;
	if (value && !(alarm_time(value, &every) && alarm_time(value + 2, &first))) return -EINVAL;
	if (first && okm_sealing()) return -ENOSYS;
	observe();
	const u64 now = kal_time_monotonic();
	if (old) alarm_report(old, now);
	if (!value) return 0;
	__atomic_store_n(&g_alarm_every, first ? every : 0, __ATOMIC_RELEASE);
	__atomic_store_n(&g_alarm_at, first ? now + first : 0, __ATOMIC_RELEASE);
	if (first) {
		__okm_sig_live = 1;
		struct kal_task task;
		if (!__atomic_exchange_n(&g_timer_runs, 1, __ATOMIC_ACQ_REL)
		    && okm_task_start(timer, 0, &task) == kal_ok)
			(void)okm_image_hold((const void*)timer);
	}
	alarm_changed();
	return 0;
}

/* A program that is replaced, and a copy of one, have no alarm. */
void __okm_sig_alarm_drop(void)
{
	__atomic_store_n(&g_alarm_at, 0, __ATOMIC_RELEASE);
	__atomic_store_n(&g_alarm_every, 0, __ATOMIC_RELEASE);
	alarm_changed();
}

/* --- requests to end ------------------------------------------------------- */

/* A request does not say which of the three it is: it is SIGINT's where that has a handler,
 * else SIGTERM's, else SIGHUP's; else one a sigwait waits for; else the first that is still
 * SIG_DFL, which ends the program; and where all three are ignored, nothing. */
static int request_signal(int* by_default)
{
	static const int order[3] = { SIGINT, SIGTERM, SIGHUP };
	*by_default = 0;
	for (int i = 0; i < 3; i++) if (HANDLER(handler_of(order[i]))) return order[i];
	for (int i = 0; i < 3; i++) if (load64(&g_awaited) & BIT(order[i])) return order[i];
	for (int i = 0; i < 3; i++)
		if (handler_of(order[i]) == (uintptr_t)SIG_DFL) { *by_default = 1; return order[i]; }
	return 0;
}

/* The environment ends the program by the signal of the first request it was given. A copy made
 * by `fork' has its original's record of that, so one whose original had been asked ends by the
 * status instead. */
static _Noreturn void end_as_asked(int sig)
{
	if (kal_process_end_as_requested && !g_copied) kal_process_end_as_requested();
	kal_exit(128 + sig);
}

/* Takes the change of the word, if nobody has: nonzero where it was this caller's. */
static int claim(kal_u32 now)
{
	kal_u32 seen = __atomic_load_n(&g_seen, __ATOMIC_ACQUIRE);
	return seen != now && __atomic_compare_exchange_n(&g_seen, &seen, now, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

static void observe(void)
{
	if (load64(&g_alarm_at)) alarm_due();
	if (!g_stop || g_standing) return;
	const kal_u32 now = __atomic_load_n(g_stop, __ATOMIC_ACQUIRE);
	if (now == __atomic_load_n(&g_seen, __ATOMIC_ACQUIRE) || !claim(now)) return;
	int by_default = 0;
	const int sig = request_signal(&by_default);
	if (!sig) return;
	set_bits(&g_asked, BIT(sig));
	if (by_default && !(first_blocked() & BIT(sig))) end_as_asked(sig);
	pend_program(sig, SI_KERNEL);
}

/* --- a program that computes ------------------------------------------------ */

/* IN THE FIRST CONTEXT, WHEREVER IT IS. Within a call of this library nothing is done: what came is looked at as the call waits
 * or ends. Outside of one the program's own code was interrupted, or the library's above its calls, as a signal interrupts either
 * on a system that has them: a handler may do what POSIX lets it do. */
static void interrupted(void* unused)
{
	(void)unused;
	pthread_t self = current();
	if (!self || self != __okm_first || !g_outside) return;
	const int kept = errno;
	g_outside = 0;
	__okm_sig_arrived();
	g_outside = 1;
	errno = kept;
}

/* Something has come that the first context has a handler for: it is interrupted where it computes. In a call it finds it itself. */
static void reach_first(int sig)
{
	if (__okm_lent() || !HANDLER(handler_of(sig)) || (first_blocked() & BIT(sig))) return;
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	for (int again = 0; again < 100 && g_outside; again++) {
		if (okm_task_interrupt(__atomic_load_n(&g_first_is, __ATOMIC_ACQUIRE), interrupted, 0) != kal_err_again) return;
		kal_time_sleep(1000000);
	}
}

/* A call begins. What the first context was at is given back to `__okm_sig_left'. */
int __okm_sig_entered(void)
{
	if (g_first_is != OKM_CONTEXT_ID()) return 0;
	const int was = g_outside;
	g_outside = 0;
	return was;
}

/* And is over: the program's own code goes on, unless the call was made by the library for itself. What came while nobody looked
 * is looked at now; what comes later interrupts. */
void __okm_sig_left(int outside)
{
	if (!g_first_is) {
		if (__okm_lent() || current() != __okm_first) return;
		__atomic_store_n(&g_first_is, OKM_CONTEXT_ID(), __ATOMIC_RELEASE);
	} else if (g_first_is != OKM_CONTEXT_ID()) return;
	g_outside = outside;
	if (!outside) return;
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	const int asked = g_stop && !g_standing && __atomic_load_n(g_stop, __ATOMIC_ACQUIRE) != __atomic_load_n(&g_seen, __ATOMIC_ACQUIRE);
	if (asked || ((load64(&g_pending) | load64(&__okm_first->okm_pending)) & ~__okm_first->okm_blocked)) interrupted(0);
}

/* A CONTEXT THAT WAITS ON THE WORD ALONE, so that a request no handler takes ends a program
 * that computes and makes no call, as it did before the requests were taken over. One that has a handler is
 * the first context's to run, which is interrupted for it where it computes; a blocked one waits. */
static void watch(void* arg)
{
	(void)arg;
	kal_u32 last = 0;
	for (;;) {
		const kal_u32 now = __atomic_load_n(g_stop, __ATOMIC_ACQUIRE);
		if (now != last) {
			last = now;
			int by_default = 0;
			const int sig = request_signal(&by_default);
			if (!g_standing && by_default && !(first_blocked() & BIT(sig)) && claim(now))
				end_as_asked(sig);
			if (!g_standing && sig && !by_default) reach_first(sig);
		}
		if (okm_task_wait((const kal_u32*)g_stop, last, 0) == kal_err_not_supported) return;
	}
}

static void start_watcher(void)
{
	struct kal_task task;
	/* An image this library is in stays while the context runs its code. */
	if (okm_task_start(watch, 0, &task) == kal_ok) (void)okm_image_hold((const void*)watch);
}

/* The requests are taken over at the first handler, or SIG_IGN, for one of the three, and are
 * not given back: openkal has no operation that does. 0 where it offers no word. */
static int take_requests(void)
{
	static volatile kal_u32 lock;
	if (__atomic_load_n(&g_stop, __ATOMIC_ACQUIRE)) return 1;
	if (!kal_process_stop_requested || okm_sealing()) return 0;
	okm_mutex_lock(&lock, OKM_STAT_FUTEX_WAITS);
	if (!g_stop) {
		const kal_u32* const word = kal_process_stop_requested();
		if (word) {
			__atomic_store_n(&g_stop, word, __ATOMIC_RELEASE);
			__okm_sig_live = 1;
			start_watcher();
		}
	}
	okm_mutex_unlock(&lock);
	return g_stop != 0;
}

/* --- delivery -------------------------------------------------------------- */

static void by_default_action(int sig)
{
	switch (sig) {
	case SIGCHLD: case SIGURG: case SIGWINCH: case SIGCONT:
		return;
	case SIGABRT:
		/* `kal_abort' is a real SIGABRT where the environment has signals, and `abort' prints nothing. */
		kal_abort((const char*)0, 0);
	default:
		if (load64(&g_asked) & BIT(sig)) end_as_asked(sig);
		kal_exit(128 + sig);
	}
}

/* 0 no handler ran; 1 one ran, installed with SA_RESTART; 3 one ran without it. */
static int run(pthread_t self, int sig)
{
	okm_mutex_lock(&g_act_lock, OKM_STAT_FUTEX_WAITS);
	const struct disposition a = g_act[sig];
	if (HANDLER(a.handler) && (a.flags & SA_RESETHAND)) g_act[sig].handler = (uintptr_t)SIG_DFL;
	okm_mutex_unlock(&g_act_lock);
	if (a.handler == (uintptr_t)SIG_IGN) return 0;
	if (a.handler == (uintptr_t)SIG_DFL) { by_default_action(sig); return 0; }

	const int code = g_code[sig];
	u64 old = self->okm_blocked;
	self->okm_blocked = old | ((a.mask | ((a.flags & SA_NODEFER) ? 0 : BIT(sig))) & ~UNBLOCKABLE);
	/* A handler is the program's own code, wherever it is run from; it may leave without returning here. */
	const int first = self == __okm_first, was = g_outside;
	if (first) g_outside = 1;
	if (a.flags & SA_SIGINFO) {
		siginfo_t info;
		ucontext_t context;
		memset(&info, 0, sizeof info);
		memset(&context, 0, sizeof context);
		info.si_signo = sig;
		info.si_code = code;
		if (sig == SIGCHLD && (code == CLD_EXITED || code == CLD_KILLED)) {
			info.si_pid = g_child_pid;
			info.si_status = g_child_status;
			info.si_uid = 1000;
		} else if (code == SI_USER || code == SI_TKILL) {
			info.si_pid = (pid_t)__syscall(SYS_getpid);
			info.si_uid = 1000;
		}
		memcpy(&context.uc_sigmask, &old, sizeof old);
		((void (*)(int, siginfo_t*, void*))a.handler)(sig, &info, &context);
		memcpy(&old, &context.uc_sigmask, sizeof old);
		old &= ~UNBLOCKABLE;
	} else {
		((void (*)(int))a.handler)(sig);
	}
	if (first) g_outside = was;
	self->okm_blocked = old;
	return (a.flags & SA_RESTART) ? 1 : 3;
}

/* Runs what is pending and not blocked here. A signal for the program as a whole is the first
 * context's unless that one blocks it. Nonzero where a handler ran: bit 1 where one of them was
 * installed without SA_RESTART. */
int __okm_sig_deliver(void)
{
	if (!__okm_sig_live) return 0;
	pthread_t self = current();
	if (!self) return 0;
	int result = 0;
	for (;;) {
		u64 program = load64(&g_pending);
		if (self != __okm_first) program &= first_blocked() | (__okm_lent() ? ~0ull : 0);
		const u64 set = (load64(&self->okm_pending) | program) & ~self->okm_blocked;
		if (!set) return result;
		const int sig = __builtin_ctzll(set) + 1;
		if (!take_bit(&self->okm_pending, BIT(sig)) && !take_bit(&g_pending, BIT(sig))) continue;
		result |= run(self, sig);
	}
}

/* Whether the next delivery here runs a handler that ends a wait which SA_RESTART would have
 * gone on with. */
int __okm_sig_due(void)
{
	pthread_t self = current();
	if (!self) return 0;
	u64 program = load64(&g_pending);
	if (self != __okm_first) program &= first_blocked() | (__okm_lent() ? ~0ull : 0);
	for (u64 set = (load64(&self->okm_pending) | program) & ~self->okm_blocked; set; set &= set - 1) {
		const int sig = __builtin_ctzll(set) + 1;
		if (HANDLER(handler_of(sig)) && !(g_act[sig].flags & SA_RESTART)) return 1;
	}
	return 0;
}

/* --- what can arrive during a wait ----------------------------------------- */

int __okm_sig_chld_handled(void) { return HANDLER(handler_of(SIGCHLD)); }

int __okm_sig_chld_wanted(void)
{
	return __okm_sig_chld_handled() || (load64(&g_awaited) & BIT(SIGCHLD)) != 0;
}

/* Whether SIGCHLD is ignored, or its zombies are not wanted: an ended child is collected. */
int __okm_sig_reaps(void)
{
	return handler_of(SIGCHLD) == (uintptr_t)SIG_IGN || (g_act[SIGCHLD].flags & SA_NOCLDWAIT) != 0;
}

/* A child has ended: `status' as `wait' reports it. Called with the child table's lock held, so
 * nothing is run here. */
void __okm_sig_child_ended(int pid, int status)
{
	if (handler_of(SIGCHLD) == (uintptr_t)SIG_IGN) return;
	if (!__okm_sig_chld_wanted() && !(first_blocked() & BIT(SIGCHLD))) return;
	g_child_pid = pid;
	g_child_status = (status & 0x7f) ? (status & 0x7f) : ((status >> 8) & 0xff);
	pend_program(SIGCHLD, (status & 0x7f) ? CLD_KILLED : CLD_EXITED);
}

/* At a system call: a request that has come since the last one, and what is pending. */
void __okm_sig_arrived(void)
{
	observe();
	__okm_sig_deliver();
}

/* A write whose far end is gone: SIGPIPE for the writing thread, which nothing hears while it
 * is ignored, as it is from the start. */
void __okm_sig_broken_pipe(void)
{
	if (handler_of(SIGPIPE) == (uintptr_t)SIG_IGN) return;
	pthread_t self = __pthread_self();
	g_code[SIGPIPE] = SI_USER;
	set_bits(&self->okm_pending, BIT(SIGPIPE));
	__okm_sig_live = 1;
	__okm_sig_deliver();
}

/* Takes what has arrived, without running anything. */
void __okm_sig_look(void)
{
	observe();
	if (__okm_sig_chld_wanted()) __okm_children_notice();
}

/* Whether waits are made in steps: a request, a child's end or an alarm may come while they
 * last. */
int __okm_sig_waits(void)
{
	return __atomic_load_n(&g_stop, __ATOMIC_ACQUIRE) != 0 || load64(&g_alarm_at) != 0
	    || __okm_sig_chld_handled();
}

/* Between two steps of a wait: runs what arrived, and answers whether the wait ends with EINTR.
 * `restartable' is a call that goes on after a handler installed with SA_RESTART. */
int __okm_sig_interrupts(int restartable)
{
	__okm_sig_look();
	const int ran = __okm_sig_deliver();
	return ran && (!restartable || (ran & 2));
}

/* At most `ns', and less where a child ends, a request arrives or the alarm is due. */
void __okm_sig_nap(kal_u64 ns)
{
	const u64 at = load64(&g_alarm_at);
	if (at) {
		const u64 now = kal_time_monotonic(), rest = at > now ? at - now : 1;
		if (rest < ns) ns = rest;
	}
	if (__okm_sig_chld_wanted() && __okm_child_nap(ns)) return;
	const kal_u32* const word = __atomic_load_n(&g_stop, __ATOMIC_ACQUIRE);
	if (word) {
		const int e = okm_task_wait(word, __atomic_load_n(&g_seen, __ATOMIC_ACQUIRE), ns);
		if (e != kal_err_not_supported) return;
	}
	kal_time_sleep(ns);
}

/* --- the calls ------------------------------------------------------------- */

/* The signals whose handler runs: those a program causes itself here, the alarm's, and the
 * three a request is delivered as. The others happen to the program, and no handler could be
 * run: among them SIGPROF and SIGVTALRM, whose timers are not provided. */
static int accepted(int sig)
{
	switch (sig) {
	case SIGHUP: case SIGINT: case SIGTERM:
	case SIGUSR1: case SIGUSR2: case SIGALRM: case SIGXCPU: case SIGXFSZ: case SIGURG:
	case SIGIO: case SIGCHLD: case SIGPIPE: case SIGABRT:
	/* The stops a terminal makes, and the going on (0.32.5). A program without job control, as one
	 * under `nohup' or of a group nobody leads, has its handler accepted elsewhere too and is never
	 * told; what it raises itself runs here. xz sets one beside five others and ends where any is
	 * refused. */
	case SIGTSTP: case SIGTTIN: case SIGTTOU: case SIGCONT:
		return 1;
	default:
		return sig >= 35;   /* the real-time ones musl does not reserve */
	}
}

long __okm_sig_action(int sig, const void* act_, void* old_, size_t masksize)
{
	const struct k_sigaction* const act = act_;
	struct k_sigaction* const old = old_;
	if (masksize > sizeof(sigset_t)) return -EINVAL;
	if (sig < 1 || sig >= _NSIG) return -EINVAL;
	/* A request that came so far is answered by the dispositions it came under. */
	observe();

	okm_mutex_lock(&g_act_lock, OKM_STAT_FUTEX_WAITS);
	const struct disposition was = g_act[sig];
	okm_mutex_unlock(&g_act_lock);

	if (act) {
		const uintptr_t h = (uintptr_t)act->handler;
		if (sig == SIGKILL || sig == SIGSTOP) return -EINVAL;
		if (sig >= 32 && sig <= 34) {                 /* musl's own */
			if (h != (uintptr_t)SIG_DFL) return -ENOSYS;
		} else if (h == (uintptr_t)SIG_DFL) {
			/* A default for SIGPIPE ends the program, which another program's process may not. */
			if (sig == SIGPIPE && __okm_lent()) return -ENOSYS;
		} else if (BIT(sig) & REQUESTS) {
			if (!take_requests()) return -ENOSYS;
		} else if (!accepted(sig) && !(h == (uintptr_t)SIG_IGN && (sig == SIGPROF || sig == SIGVTALRM))) {
			return -ENOSYS;
		}
		struct disposition now = { h, act->flags, 0, 0 };
#ifdef SA_RESTORER
		now.restorer = (uintptr_t)act->restorer;
#endif
		memcpy(&now.mask, act->mask, sizeof now.mask);
		okm_mutex_lock(&g_act_lock, OKM_STAT_FUTEX_WAITS);
		g_act[sig] = now;
		okm_mutex_unlock(&g_act_lock);
		/* Setting a signal to be ignored discards what is pending of it. */
		if (h == (uintptr_t)SIG_IGN || (h == (uintptr_t)SIG_DFL && (sig == SIGCHLD || sig == SIGURG))) {
			take_bit(&g_pending, BIT(sig));
			pthread_t self = current();
			if (self) take_bit(&self->okm_pending, BIT(sig));
		}
		if (HANDLER(h)) __okm_sig_live = 1;
	}
	if (old) {
		const size_t n = masksize < sizeof old->mask ? masksize : sizeof old->mask;
		memset(old, 0, offsetof(struct k_sigaction, mask) + n);
		old->handler = (void (*)(int))was.handler;
		old->flags = was.flags;
#ifdef SA_RESTORER
		old->restorer = (void (*)(void))was.restorer;
#endif
		memcpy(old->mask, &was.mask, n);
	}
	return 0;
}

static u64 read_set(const void* set, size_t size)
{
	u64 s = 0;
	if (set) memcpy(&s, set, size < sizeof s ? size : sizeof s);
	return s;
}

static void write_set(void* set, size_t size, u64 s)
{
	memset(set, 0, size);
	memcpy(set, &s, size < sizeof s ? size : sizeof s);
}

long __okm_sig_procmask(int how, const void* set, void* old, size_t size)
{
	if (size > sizeof(sigset_t)) return -EINVAL;
	pthread_t self = __pthread_self();
	const u64 s = read_set(set, size);
	const u64 was = self->okm_blocked;
	if (set) {
		u64 now;
		switch (how) {
		case SIG_BLOCK:   now = was | s; break;
		case SIG_UNBLOCK: now = was & ~s; break;
		case SIG_SETMASK: now = s; break;
		default: return -EINVAL;
		}
		self->okm_blocked = now & ~UNBLOCKABLE;
	}
	if (old) write_set(old, size, was);
	return 0;
}

long __okm_sig_pending(void* set, size_t size)
{
	if (size > sizeof(sigset_t)) return -EINVAL;
	observe();
	pthread_t self = __pthread_self();
	write_set(set, size, (load64(&self->okm_pending) | load64(&g_pending)) & self->okm_blocked);
	return 0;
}

/* Waits for a handler to run, with `mask' as the mask where one is given (sigsuspend, pause). */
long __okm_sig_suspend(const void* mask, size_t size)
{
	if (mask && size > sizeof(sigset_t)) return -EINVAL;
	pthread_t self = __pthread_self();
	const u64 was = self->okm_blocked;
	if (mask) self->okm_blocked = read_set(mask, size) & ~UNBLOCKABLE;
	__okm_sig_live = 1;
	for (;;) {
		__okm_sig_look();
		if (__okm_sig_deliver()) break;
		__okm_sig_nap(OKM_STEP_NS);
	}
	self->okm_blocked = was;
	return -EINTR;
}

long __okm_sig_timedwait(const void* set, siginfo_t* info, const struct timespec* bound, size_t size)
{
	if (size > sizeof(sigset_t)) return -EINVAL;
	if (bound && (bound->tv_nsec < 0 || bound->tv_nsec >= 1000000000 || bound->tv_sec < 0)) return -EINVAL;
	const u64 want = read_set(set, size) & ~UNBLOCKABLE;
	/* Waiting for one of the requests takes them over: it would not come otherwise. */
	if (want & REQUESTS) take_requests();
	const kal_u64 end = bound ? kal_time_monotonic()
		+ (kal_u64)bound->tv_sec * 1000000000u + (kal_u64)bound->tv_nsec : 0;
	set_bits(&g_awaited, want);
	__okm_sig_live = 1;
	pthread_t self = __pthread_self();
	long result;
	for (;;) {
		__okm_sig_look();
		const u64 hit = (load64(&self->okm_pending) | load64(&g_pending)) & want;
		if (hit) {
			const int sig = __builtin_ctzll(hit) + 1;
			if (!take_bit(&self->okm_pending, BIT(sig)) && !take_bit(&g_pending, BIT(sig))) continue;
			if (info) {
				memset(info, 0, sizeof *info);
				info->si_signo = sig;
				info->si_code = g_code[sig];
				if (sig == SIGCHLD) { info->si_pid = g_child_pid; info->si_status = g_child_status; }
			}
			result = sig;
			break;
		}
		if (__okm_sig_deliver()) { result = -EINTR; break; }
		kal_u64 step = OKM_STEP_NS;
		if (bound) {
			const kal_u64 now = kal_time_monotonic();
			if (now >= end) { result = -EAGAIN; break; }
			if (end - now < step) step = end - now;
		}
		__okm_sig_nap(step);
	}
	__atomic_fetch_and(&g_awaited, ~want, __ATOMIC_ACQ_REL);
	return result;
}

/* A signal for another thread of this program (`pthread_kill'). It is kept for a thread that
 * blocks it, which a `sigwait' there takes. Otherwise no handler can be run there, so one is
 * refused, and a default takes its effect on the program. */
static long send_thread(pthread_t self, int sig, int tid, int code)
{
	const uintptr_t h = handler_of(sig);
	if (h == (uintptr_t)SIG_IGN) return 0;
	int kept = 0;
	__tl_lock();
	for (pthread_t t = self->next; t != self; t = t->next) {
		if (t->tid != tid) continue;
		if (t->okm_blocked & BIT(sig)) {
			g_code[sig] = code;
			set_bits(&t->okm_pending, BIT(sig));
			__okm_sig_live = 1;
			kept = 1;
		}
		break;
	}
	__tl_unlock();
	if (kept) return 0;
	if (HANDLER(h)) return -ENOSYS;
	by_default_action(sig);
	return 0;
}

/* `kill' of this program (`tid' zero), `raise' and `pthread_kill'. The handler runs as the call
 * returns, or where the mask lets it. */
long __okm_sig_send(int sig, int tid, int code)
{
	if (sig == 0) return 0;
	if (sig < 0 || sig >= _NSIG) return -EINVAL;
	if (sig >= 32 && sig <= 34) return -ENOSYS;   /* musl's own: SIGCANCEL and its like */
	switch (sig) {
	/* openkal has no operation that stops a program and lets another resume it: of these a handler
	 * runs, and no default. */
	case SIGTSTP: case SIGTTIN: case SIGTTOU:
		if (handler_of(sig) != (uintptr_t)SIG_DFL) break;
		__attribute__((__fallthrough__));
	case SIGSTOP:
		return -ENOSYS;
	case SIGKILL:
		kal_exit(128 + SIGKILL);
	default:
		break;
	}
	pthread_t self = __pthread_self();
	if (tid && tid != self->tid && tid != (int)OKM_CONTEXT_ID()) return send_thread(self, sig, tid, code);
	g_code[sig] = code;
	if (tid || !(self->okm_blocked & BIT(sig))) set_bits(&self->okm_pending, BIT(sig));
	else set_bits(&g_pending, BIT(sig));
	__okm_sig_live = 1;
	return 0;
}

/* --- duplication and replacement ------------------------------------------- */

/* In a copy of the program (`fork') nothing is pending, and there is one context. */
void __okm_sig_forked(void)
{
	pthread_t self = current();
	if (self) self->okm_pending = 0;
	g_first_is = 0;    /* the copy's context has another identity, which it says as this call ends */
	g_outside = 0;
	g_pending = 0;
	g_awaited = 0;
	g_standing = 0;
	g_timer_runs = 0;
	__okm_sig_alarm_drop();
	if (g_stop) {
		/* The copy is a program of its own: it has taken no request over until it asks, one ends it
		 * until then, and its word is zero until one comes (openkal process.h). An
		 * implementation of before openkal-linux 0.28.19 counts on from what the original was asked:
		 * where that is something, what stands there is taken for it. */
		if (g_seen) g_seen = *g_stop;
		g_copied = g_seen != 0;
		g_stop = kal_process_stop_requested();
		if (g_stop) start_watcher();
	}
}

/* `execve', whose image waits for the program it became (okm_syscall.c). Handlers become the
 * default, and a request made of this image is passed on to that program. Returns nonzero where
 * requests were taken over, and the waiter has to do so. */
int __okm_sig_stand_for(void)
{
	if (!g_stop) return 0;
	g_standing = 1;
	for (int sig = 1; sig < _NSIG; sig++)
		if (HANDLER(g_act[sig].handler)) g_act[sig].handler = (uintptr_t)SIG_DFL;
	return 1;
}

/* Whether a request arrived that this image does not ignore. */
int __okm_sig_passes_on(void)
{
	if (!g_stop) return 0;
	const kal_u32 now = __atomic_load_n(g_stop, __ATOMIC_ACQUIRE);
	if (!claim(now)) return 0;
	return handler_of(SIGINT) == (uintptr_t)SIG_DFL || handler_of(SIGTERM) == (uintptr_t)SIG_DFL
	    || handler_of(SIGHUP) == (uintptr_t)SIG_DFL;
}

/* The program this image became was ended by `sig': where it was asked for here too, this image
 * ends the same way. */
void __okm_sig_ended_as(int sig)
{
	if (g_stop && __atomic_load_n(g_stop, __ATOMIC_ACQUIRE) && sig <= 64 && (BIT(sig) & REQUESTS)) end_as_asked(sig);
}
