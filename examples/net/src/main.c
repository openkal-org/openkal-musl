/* A POSIX program that names no openkal symbol.
 *
 * THAT IS THE WHOLE OF THE CRITERION. This package's claim is that a program
 * written for POSIX runs above openkal without being rewritten, and a probe that
 * called `kal_conn_open' to check that `connect' works would be checking the
 * wrong thing. Nothing below is conditional on which implementation is beneath;
 * the same source is what a program in the index would contain.
 *
 * What it exercises is three of the routes openkal 0.8 made possible and this
 * port added: the socket family upon `openkal.conn', the datagram family upon
 * `openkal.datagram', and readiness upon `openkal.timeout'. Reported as
 * mcpplibs/openkal-linux#13. The fourth --- duplicating the calling image upon
 * `openkal.space' --- is examples/subprocess, because it is a different subject
 * and its environment's answer may honestly be no.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <unistd.h>
#include "../../../tests/mtest_protocol.h"

static int failures = 0;

static void check(int ok, const char* what)
{
	mtp_observe(what, ok);
	if (!ok) { printf("FAIL: %s (errno=%d)\n", what, errno); failures++; }
	else printf("ok: %s\n", what);
}

/* The loopback address, written out. `inet_pton' would be a second thing under
 * test, and this program is about the socket calls. */
static void loopback(struct sockaddr_in* a, unsigned short port)
{
	memset(a, 0, sizeof *a);
	a->sin_family = AF_INET;
	a->sin_port = htons(port);
	a->sin_addr.s_addr = htonl(0x7f000001u);
}

static unsigned short port_of(int fd)
{
	struct sockaddr_in a;
	socklen_t n = sizeof a;
	memset(&a, 0, sizeof a);
	return getsockname(fd, (struct sockaddr*)&a, &n) == 0 ? ntohs(a.sin_port) : 0;
}

/* The errno of a call that is to fail; 0 where it did not. */
static int error_of(int result) { return result < 0 ? errno : 0; }

/* A PORT IS A SOCKET'S FROM `bind', AND `bind' IS WHERE ONE THAT IS ANOTHER'S IS
 * REFUSED (openkal-musl#10). A server that is given port zero reads its port
 * before it listens, and one whose port is taken tries the next. */
static void ports(void)
{
	struct sockaddr_in at;
	const struct sockaddr* const to = (const struct sockaddr*)&at;

	const int lis = socket(AF_INET, SOCK_STREAM, 0);
	check(port_of(lis) == 0, "a socket that is not bound has no port");
	loopback(&at, 0);
	check(bind(lis, to, sizeof at) == 0, "a stream socket is bound to port zero");
	const unsigned short port = port_of(lis);
	check(port != 0, "and has a port before it listens");
	check(error_of(bind(lis, to, sizeof at)) == EINVAL, "it is not bound a second time");
	check(listen(lis, 4) == 0 && port_of(lis) == port, "the port it listens at is that one");

	loopback(&at, port);
	const int second = socket(AF_INET, SOCK_STREAM, 0);
	check(error_of(bind(second, to, sizeof at)) == EADDRINUSE, "another socket is refused the port by `bind'");
	loopback(&at, 0);
	check(bind(second, to, sizeof at) == 0 && port_of(second) != port, "and takes one that is free after it");
	close(second);

	/* What a client states before it connects is kept or refused. */
	const int from = socket(AF_INET, SOCK_STREAM, 0);
	check(bind(from, to, sizeof at) == 0, "a client is bound to an address");
	loopback(&at, port);
	check(connect(from, to, sizeof at) == 0, "and connects");
	struct sockaddr_in seen;
	socklen_t n = sizeof seen;
	const int got = accept(lis, (struct sockaddr*)&seen, &n);
	check(got >= 0 && seen.sin_addr.s_addr == at.sin_addr.s_addr && ntohs(seen.sin_port) == port_of(from),
	      "its peer sees the address and the port it has");
	close(from);
	close(got);

	const int told = socket(AF_INET, SOCK_STREAM, 0);
	loopback(&at, 0);
	check(bind(told, to, sizeof at) == 0, "a client is bound");
	const unsigned short own = port_of(told);
	loopback(&at, port);
	const int e = error_of(connect(told, to, sizeof at));
	check(own != 0 && (e == EADDRNOTAVAIL || (e == 0 && port_of(told) == own)),
	      "once it was told its port it connects from that one, or not at all");
	close(told);

	close(lis);
	const int late = socket(AF_INET, SOCK_STREAM, 0);
	check(error_of(connect(late, to, sizeof at)) == ECONNREFUSED, "where nothing listens a connection is refused");
	close(late);

	/* 203.0.113.0/24 is kept for documentation: no machine has an address of it. */
	at.sin_addr.s_addr = htonl(0xcb007107u);
	const int elsewhere = socket(AF_INET, SOCK_STREAM, 0);
	check(error_of(bind(elsewhere, to, sizeof at)) == EADDRNOTAVAIL, "a port is not taken at another machine's address");
	close(elsewhere);

	const int a = socket(AF_INET, SOCK_DGRAM, 0), b = socket(AF_INET, SOCK_DGRAM, 0);
	loopback(&at, 0);
	check(bind(a, to, sizeof at) == 0 && port_of(a) != 0, "a datagram socket has its port from `bind' as well");
	loopback(&at, port_of(a));
	check(error_of(bind(b, to, sizeof at)) == EADDRINUSE, "and another is refused it");
	close(a);
	close(b);
}

/* A datagram socket of IPv6 that was not bound sends. It was one of IPv4 beneath
 * until 0.32.0. A machine may have no IPv6, which its `bind' says. */
static void sixth_version(void)
{
	struct sockaddr_in6 at;
	socklen_t n = sizeof at;
	memset(&at, 0, sizeof at);
	at.sin6_family = AF_INET6;
	at.sin6_addr.s6_addr[15] = 1;
	const int rx = socket(AF_INET6, SOCK_DGRAM, 0);
	if (rx < 0 || bind(rx, (struct sockaddr*)&at, sizeof at) != 0) {
		printf("   no IPv6 on this machine (errno=%d)\n", errno);
		close(rx);
		return;
	}
	check(getsockname(rx, (struct sockaddr*)&at, &n) == 0 && at.sin6_port != 0, "a datagram socket of IPv6 is bound");
	const int tx = socket(AF_INET6, SOCK_DGRAM, 0);
	check(sendto(tx, "six", 3, 0, (struct sockaddr*)&at, sizeof at) == 3, "one that is not bound sends to it");
	char in[8] = { 0 };
	struct pollfd pf = { rx, POLLIN, 0 };
	check(poll(&pf, 1, 2000) == 1 && recv(rx, in, sizeof in, 0) == 3 && !memcmp(in, "six", 3), "and the message arrives");
	close(tx);
	close(rx);
}

/* As many as there are descriptors for, less those the program has. The table of
 * sockets had 128 entries until 0.32.2 and `socket' reported ENFILE. */
static void many(void)
{
	enum { N = 1000 };
	static int all[N];
	int made = 0;
	while (made < N && (all[made] = socket(AF_INET, SOCK_STREAM, 0)) >= 0) made++;
	check(made == N, "a thousand sockets are made at once");
	int closed = 0;
	for (int i = 0; i < made; i++) closed += close(all[i]) == 0;
	check(closed == made, "and closed");
}

/* Two sockets that are connected to each other, and descriptors that are asked not to wait in the older way
 * (0.32.5): what a program's event loop wakes itself by. */
static void pair(void)
{
	int end[2] = { -1, -1 };
	const int made = socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, end);
	check(made == 0 && end[0] != end[1] && (fcntl(end[1], F_GETFD) & FD_CLOEXEC), "two connected sockets are made");
	if (made == 0) {
		char got[8] = { 0 };
		check(write(end[0], "there", 5) == 5 && read(end[1], got, sizeof got) == 5 && !memcmp(got, "there", 5)
		      && send(end[1], "back", 4, 0) == 4 && recv(end[0], got, sizeof got, 0) == 4 && !memcmp(got, "back", 4),
		      "what is written to one is read from the other, both ways");
		struct sockaddr_un a;
		socklen_t n = sizeof a;
		check(getsockname(end[0], (struct sockaddr*)&a, &n) == 0 && a.sun_family == AF_UNIX && n == sizeof a.sun_family,
		      "it has a family and no name");
		int on = 1;
		check(ioctl(end[1], FIONBIO, &on) == 0 && (fcntl(end[1], F_GETFL) & O_NONBLOCK)
		      && error_of((int)read(end[1], got, sizeof got)) == EAGAIN, "asked not to wait, it does not");
		on = 0;
		check(ioctl(end[1], FIONBIO, &on) == 0 && !(fcntl(end[1], F_GETFL) & O_NONBLOCK), "and waits again");
		struct pollfd p = { end[1], POLLIN, 0 };
		check(poll(&p, 1, 0) == 0 && write(end[0], "x", 1) == 1 && poll(&p, 1, 1000) == 1 && (p.revents & POLLIN)
		      && read(end[1], got, 1) == 1, "one that has something says so");
		check(close(end[0]) == 0 && read(end[1], got, sizeof got) == 0 && close(end[1]) == 0, "and the end of the one is the other's end of input");
	}
	check(error_of(socketpair(AF_INET, SOCK_STREAM, 0, end)) == EOPNOTSUPP, "the internet's sockets come in no pairs");

	int both[2], on = 1;
	char c;
	check(pipe(both) == 0 && ioctl(both[0], FIONBIO, &on) == 0 && error_of((int)read(both[0], &c, 1)) == EAGAIN,
	      "a pipe is asked not to wait in the same way");
	check(close(both[0]) == 0 && close(both[1]) == 0 && error_of(ioctl(both[0], FIONBIO, &on)) == EBADF, "and one that is closed is none");
}

int main(void)
{
	/* The mtest protocol where a runner asked for it (tests/mtest_protocol.h). */
	if (mtp_begin("net")) return 0;
	/* Unbuffered, so that a run that stops says how far it got. */
	setbuf(stdout, NULL);

	printf("-- openkal-musl network probe --\n");

	pair();

	/* --- a listener, and the endpoint the environment chose ----------------- */

	const int lis = socket(AF_INET, SOCK_STREAM, 0);
	check(lis >= 0, "a stream socket is made");
	if (lis < 0) { printf("-- failures: %d --\n", failures); return 1; }

	struct sockaddr_in want;
	loopback(&want, 0);
	check(bind(lis, (struct sockaddr*)&want, sizeof want) == 0, "it is bound to port zero");
	check(listen(lis, 4) == 0, "it listens");

	/* PORT ZERO ASKS THE ENVIRONMENT TO CHOOSE, and a program that must
	 * publish where it is listening has no other way to learn it. This is the
	 * enquiry `kal_conn_endpoint' answers for a listener. */
	struct sockaddr_in got;
	socklen_t glen = sizeof got;
	check(getsockname(lis, (struct sockaddr*)&got, &glen) == 0
	      && glen == sizeof got && ntohs(got.sin_port) != 0,
	      "the port it was given is reported back");
	printf("   listening on 127.0.0.1:%u\n", (unsigned)ntohs(got.sin_port));

	/* --- nothing is pending yet --------------------------------------------- */

	struct pollfd pf = { lis, POLLIN, 0 };
	check(poll(&pf, 1, 0) == 0, "polling the listener reports nothing yet");

	check(fcntl(lis, F_SETFL, O_NONBLOCK) == 0, "the listener is made non-blocking");
	errno = 0;
	check(accept(lis, NULL, NULL) < 0 && errno == EAGAIN,
	      "a non-blocking accept with nothing pending reports EAGAIN");
	check(fcntl(lis, F_SETFL, 0) == 0, "and blocking again");

	/* --- a connection ------------------------------------------------------- */

	const int cli = socket(AF_INET, SOCK_STREAM, 0);
	check(cli >= 0, "a second stream socket is made");
	check(connect(cli, (struct sockaddr*)&got, sizeof got) == 0, "it connects");

	pf.revents = 0;
	check(poll(&pf, 1, 2000) == 1 && (pf.revents & POLLIN),
	      "the listener is now readable");

	struct sockaddr_in from;
	socklen_t flen = sizeof from;
	const int srv = accept(lis, (struct sockaddr*)&from, &flen);
	check(srv >= 0, "the connection is accepted");
	check(from.sin_family == AF_INET && ntohl(from.sin_addr.s_addr) == 0x7f000001u,
	      "and the peer it names is the loopback address");

	struct sockaddr_in peer;
	socklen_t plen = sizeof peer;
	check(getpeername(cli, (struct sockaddr*)&peer, &plen) == 0
	      && ntohs(peer.sin_port) == ntohs(got.sin_port),
	      "the client's peer is the port it connected to");

	/* --- bytes, both ways --------------------------------------------------- */

	check(write(cli, "ping", 4) == 4, "four bytes are written to the connection");

	char in[16];
	memset(in, 0, sizeof in);
	/* READ IN A LOOP. A read of a connection may report fewer bytes than
	 * were sent, on every system --- and this port answers a readiness enquiry
	 * by holding one byte, so a poll before a read makes the short read the
	 * ordinary case rather than a rare one. A program that assumed otherwise
	 * would be asserting something POSIX does not promise. */
	size_t have = 0;
	while (have < 4) {
		const ssize_t r = read(srv, in + have, 4 - have);
		if (r <= 0) break;
		have += (size_t)r;
	}
	check(have == 4 && memcmp(in, "ping", 4) == 0, "and arrive at the other end");

	check(send(srv, "pong", 4, 0) == 4, "four are sent back");
	memset(in, 0, sizeof in);
	have = 0;
	while (have < 4) {
		const ssize_t r = recv(cli, in + have, 4 - have, 0);
		if (r <= 0) break;
		have += (size_t)r;
	}
	check(have == 4 && memcmp(in, "pong", 4) == 0, "and arrive back");

	/* --- what a readiness enquiry held, and the rest ------------------------- */

	/* A `poll' holds one byte to make its answer true. The call that delivers
	 * the byte delivers what else has arrived with it: `read' did, and `recv',
	 * `recvfrom' and `recvmsg' returned the one byte until 0.29.3, so a client
	 * that polls before each `recv' took 1000 bytes in 1000 calls
	 * (openkal-musl#52). A kernel's socket returns the 1000 in one. */
	{
		char out[1000], big[4096];
		memset(out, 'x', sizeof out);
		check(send(srv, out, sizeof out, 0) == (ssize_t)sizeof out, "a thousand bytes are sent in one call");
		struct pollfd rp = { cli, POLLIN, 0 };
		check(poll(&rp, 1, 2000) == 1 && (rp.revents & POLLIN), "the connection is readable");
		long got1000 = 0, calls = 0, first = 0;
		while (got1000 < (long)sizeof out) {
			if (calls && poll(&rp, 1, 2000) != 1) break;
			const ssize_t r = recv(cli, big, sizeof big, 0);
			if (r <= 0) break;
			if (calls++ == 0) first = r;
			got1000 += r;
		}
		printf("   poll + recv: the first call returned %ld bytes, %ld calls for 1000\n", first, calls);
		check(got1000 == (long)sizeof out, "the thousand arrive through poll and recv");
		check(first > 1, "a recv after a poll returns what has arrived, not the one byte the poll held");

		check(send(srv, out, sizeof out, 0) == (ssize_t)sizeof out, "a thousand more are sent");
		check(poll(&rp, 1, 2000) == 1 && (rp.revents & POLLIN), "the connection is readable again");
		char head[8], tail[4096];
		struct iovec iov[2] = { { head, sizeof head }, { tail, sizeof tail } };
		struct msghdr mh;
		memset(&mh, 0, sizeof mh);
		mh.msg_iov = iov; mh.msg_iovlen = 2;
		const ssize_t m = recvmsg(cli, &mh, 0);
		printf("   poll + recvmsg: the call returned %ld bytes\n", (long)m);
		check(m > (ssize_t)sizeof head, "a recvmsg after a poll fills its first buffer and goes on to the second");
		long left = (long)sizeof out - (long)m;
		while (left > 0) {
			const ssize_t r = recv(cli, big, sizeof big, 0);
			if (r <= 0) break;
			left -= r;
		}
		check(left == 0, "and the rest of the thousand follow");
	}

	/* --- half-closure ------------------------------------------------------- */

	check(shutdown(cli, SHUT_WR) == 0, "the client ends its half of the connection");
	const ssize_t eof = read(srv, in, sizeof in);
	check(eof == 0, "and the server observes the end of input");

	check(close(cli) == 0, "the client is closed");
	check(close(srv) == 0, "the server end is closed");
	check(close(lis) == 0, "the listener is closed");

	ports();
	sixth_version();
	many();

	/* --- datagrams ----------------------------------------------------------- */

	const int a = socket(AF_INET, SOCK_DGRAM, 0);
	const int b = socket(AF_INET, SOCK_DGRAM, 0);
	check(a >= 0 && b >= 0, "two datagram sockets are made");

	struct sockaddr_in abind;
	loopback(&abind, 0);
	check(bind(a, (struct sockaddr*)&abind, sizeof abind) == 0, "one is bound");
	socklen_t alen = sizeof abind;
	check(getsockname(a, (struct sockaddr*)&abind, &alen) == 0 && ntohs(abind.sin_port) != 0,
	      "and reports the port it was given");

	check(sendto(b, "dgram", 5, 0, (struct sockaddr*)&abind, sizeof abind) == 5,
	      "a message is sent to it");

	struct pollfd df = { a, POLLIN, 0 };
	check(poll(&df, 1, 2000) == 1 && (df.revents & POLLIN),
	      "the receiving socket becomes readable");

	char msg[32];
	struct sockaddr_in sender;
	socklen_t slen = sizeof sender;
	memset(msg, 0, sizeof msg);
	const ssize_t got_n = recvfrom(a, msg, sizeof msg, 0, (struct sockaddr*)&sender, &slen);
	/* THE MESSAGE ARRIVES WHOLE, WHICH IS THE PROPERTY THAT DISTINGUISHES A
	 * DATAGRAM FROM A STREAM. A loop here would hide a port that had split it. */
	check(got_n == 5 && memcmp(msg, "dgram", 5) == 0, "the whole message arrives at once");
	check(sender.sin_family == AF_INET && ntohl(sender.sin_addr.s_addr) == 0x7f000001u,
	      "and it names who sent it");

	check(close(a) == 0 && close(b) == 0, "both datagram sockets are closed");

	/* --- select over a set --------------------------------------------------- */

	int pipefd[2];
	check(pipe(pipefd) == 0, "a pipe is made");
	check(write(pipefd[1], "x", 1) == 1, "a byte is put into it");

	fd_set rd;
	FD_ZERO(&rd);
	FD_SET(pipefd[0], &rd);
	struct timeval tv = { 2, 0 };
	check(select(pipefd[0] + 1, &rd, NULL, NULL, &tv) == 1 && FD_ISSET(pipefd[0], &rd),
	      "select reports the read end ready");
	char one = 0;
	check(read(pipefd[0], &one, 1) == 1 && one == 'x', "and the byte is still there to read");
	close(pipefd[0]);
	close(pipefd[1]);

	printf("-- failures: %d --\n", failures);
	return failures ? 1 : 0;
}
