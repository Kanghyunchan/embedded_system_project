/*
 * link.c - 렌더러(stadium) 연결                              담당: A
 *
 * 메시지 형식은 include/bb_stadium.h. 확인은 C의 렌더러 없이도 된다:
 *   - 렌더러 없이 ./baseball 실행 → 게임이 평소처럼 돌아야 한다
 *   - 경기 중 stadium을 죽였다 켜기 → 다음 투구부터 화면이 다시 붙어야 한다
 */
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include "link.h"
#include "bb_stadium.h"

static int fd = -1;

void link_init(void)
{
	/* 렌더러가 죽은 뒤 send()하면 SIGPIPE로 baseball까지 죽는다. 무시하고 EPIPE로 받는다 */
	signal(SIGPIPE, SIG_IGN);
}

int link_connected(void)
{
	return fd >= 0;
}

void link_close(void)
{
	if (fd >= 0)
		close(fd);
	fd = -1;
}

void link_try_connect(void)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };

	if (fd >= 0)
		return;

	fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	if (fd < 0)
		return;
	strncpy(a.sun_path, BB_STADIUM_SOCK, sizeof(a.sun_path) - 1);

	/* ENOENT(소켓 파일 없음), ECONNREFUSED(렌더러 꺼짐) 등 = 렌더러 없음. 조용히 포기 */
	if (connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0)
		link_close();
}

/* 보내기 실패 = 렌더러가 사라짐 → 닫고 없음 상태로 */
static void send_msg(const void *m, size_t len)
{
	if (fd < 0)
		return;
	/* EAGAIN도 닫는다: 렌더러가 메시지를 못 받을 만큼 멈춘 것 */
	if (send(fd, m, len, MSG_NOSIGNAL) != (ssize_t)len)
		link_close();
}

void link_ready(uint32_t seq)
{
	struct bb_msg_ready m = { { MSG_READY, seq } };

	send_msg(&m, sizeof(m));
}

void link_hit(uint32_t seq, enum pitch p, long err_ms, unsigned clicks, const struct hit *h)
{
	static struct bb_msg_hit m;	/* 약 13KB: 스택 대신 static */

	if (fd < 0)
		return;			/* 13KB 복사도 하지 않는다 */
	m.h.type = MSG_HIT;
	m.h.seq = seq;
	m.pitch = p;
	m.err_ms = (int32_t)err_ms;
	m.clicks = clicks;
	m.hit = *h;
	send_msg(&m, sizeof(m));
}

void link_miss(uint32_t seq, enum result r)
{
	struct bb_msg_miss m = { { MSG_MISS, seq }, r };

	send_msg(&m, sizeof(m));
}

static long long now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void link_wait_anim(uint32_t seq, int first_ms)
{
	static char buf[BB_MSG_MAX];
	long long deadline;

	if (fd < 0)
		return;

	deadline = now_ms() + first_ms;	/* 처음엔 ANIM_LEN만 기다린다 */
	for (;;) {
		struct pollfd pfd = { .fd = fd, .events = POLLIN };
		struct bb_msg_hdr h;
		long long left = deadline - now_ms();
		ssize_t n;
		int r;

		if (left <= 0)
			return;			/* 시간 초과: 게임은 그냥 진행 */

		r = poll(&pfd, 1, (int)left);
		if (r < 0) {
			if (errno == EINTR)
				continue;
			link_close();
			return;
		}
		if (r == 0)
			return;			/* 타임아웃 */
		/* 끊겼어도 받을 메시지가 남아 있을 수 있으니 POLLIN이 먼저다 */
		if (!(pfd.revents & POLLIN)) {
			link_close();		/* POLLHUP / POLLERR / POLLNVAL */
			return;
		}

		n = recv(fd, buf, sizeof(buf), 0);
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
			continue;
		if (n <= 0) {
			link_close();		/* 0 = 렌더러가 닫음, <0 = 오류 */
			return;
		}
		if ((size_t)n < sizeof(h))
			continue;		/* 깨진 메시지 */
		memcpy(&h, buf, sizeof(h));
		if (h.seq != seq)
			continue;		/* 지난 타석의 늦은 응답 */

		if (h.type == MSG_ANIM_LEN && (size_t)n >= sizeof(struct bb_msg_anim_len)) {
			struct bb_msg_anim_len al;

			memcpy(&al, buf, sizeof(al));
			deadline = now_ms() + al.ms + BB_ANIM_GRACE_MS;
		} else if (h.type == MSG_ANIM_DONE) {
			return;
		}
	}
}
