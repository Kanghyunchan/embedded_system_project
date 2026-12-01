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
	if (fd >= 0)
		return;
	/*
	 * TODO(A):
	 *  fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)
	 *  struct sockaddr_un a = { .sun_family = AF_UNIX }; strcpy(a.sun_path, BB_STADIUM_SOCK)
	 *  connect() 실패하면 (ENOENT, ECONNREFUSED = 렌더러 없음) 조용히 link_close()
	 *  유닉스 소켓 connect는 바로 끝나므로 EINPROGRESS는 신경 쓰지 않아도 된다.
	 */
}

/* 보내기 실패 = 렌더러가 사라짐 → 닫고 없음 상태로 */
static void send_msg(const void *m, size_t len) __attribute__((unused));
static void send_msg(const void *m, size_t len)
{
	(void)m;
	(void)len;
	/*
	 * TODO(A):
	 *  fd < 0 이면 return
	 *  send(fd, m, len, MSG_NOSIGNAL) != len 이면 link_close()
	 *  (EAGAIN도 닫는다: 렌더러가 메시지를 못 받을 만큼 멈춘 것)
	 */
}

void link_ready(uint32_t seq)
{
	(void)seq;
	/* TODO(A): struct bb_msg_ready m = { { MSG_READY, seq } }; send_msg(&m, sizeof(m)) */
}

void link_hit(uint32_t seq, enum pitch p, long err_ms, unsigned clicks, const struct hit *h)
{
	(void)seq;
	(void)p;
	(void)err_ms;
	(void)clicks;
	(void)h;
	/*
	 * TODO(A): struct bb_msg_hit m; m.h = { MSG_HIT, seq };
	 *  m.pitch = p; m.err_ms = err_ms; m.clicks = clicks; m.hit = *h; send_msg
	 *  (약 13KB. 스택에 잡아도 되지만 static으로 두면 더 안전하다)
	 */
}

void link_miss(uint32_t seq, enum result r)
{
	(void)seq;
	(void)r;
	/* TODO(A): struct bb_msg_miss m = { { MSG_MISS, seq }, r }; send_msg */
}

void link_wait_anim(uint32_t seq, int first_ms)
{
	(void)seq;
	(void)first_ms;
	/*
	 * TODO(A):
	 *  fd < 0 이면 return
	 *  deadline = 지금 + first_ms   (CLOCK_MONOTONIC)
	 *  반복:
	 *    남은 시간이 0 이하면 return
	 *    poll(fd, POLLIN, 남은 ms) → 0이면 return (타임아웃), POLLHUP/POLLERR면 link_close() 후 return
	 *    recv(fd, buf, BB_MSG_MAX, 0) → 0 이하면 link_close() 후 return
	 *    hdr.seq != seq 이면 무시 (지난 타석의 늦은 응답)
	 *    MSG_ANIM_LEN : deadline = 지금 + ms + BB_ANIM_GRACE_MS
	 *    MSG_ANIM_DONE: return
	 */
}
