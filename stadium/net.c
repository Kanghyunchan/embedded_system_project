/*
 * net.c - baseball과의 소켓 (stadium이 서버)                 담당: C
 *
 * 메시지 형식: include/bb_stadium.h
 * 확인: ./stadium 을 띄운 뒤 make fake && ./fake_game (A의 link.c가 끝나면 동작)
 *
 * 원칙: 화면은 절대 멈추지 않는다. 모든 소켓은 논블로킹, 매 프레임 한 번씩 확인만 한다.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include "stadium.h"

static int lfd = -1;	/* listen */
static int cfd = -1;	/* 연결된 baseball, 한 번에 하나 */

int net_listen(void)
{
	/*
	 * TODO(C):
	 *  unlink(BB_STADIUM_SOCK)                  ← 지난 실행이 남긴 파일 제거
	 *  lfd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)
	 *  bind(lfd, sockaddr_un{BB_STADIUM_SOCK}), listen(lfd, 1)
	 *  실패하면 -1 (화면만 뜬다)
	 */
	return lfd;
}

static void send_msg(const void *m, size_t len)
{
	if (cfd < 0)
		return;
	if (send(cfd, m, len, MSG_NOSIGNAL) != (ssize_t)len) {
		close(cfd);
		cfd = -1;
	}
}

void net_send_anim_len(uint32_t seq, uint32_t ms)
{
	struct bb_msg_anim_len m = { { MSG_ANIM_LEN, seq }, ms };

	send_msg(&m, sizeof(m));
}

void net_send_done(uint32_t seq)
{
	struct bb_msg_anim_done m = { { MSG_ANIM_DONE, seq } };

	send_msg(&m, sizeof(m));
}

void net_poll(struct scene *sc)
{
	(void)sc;
	/*
	 * TODO(C):
	 *  1. lfd >= 0 이고 새 연결이 있으면 accept4(lfd, NULL, NULL, SOCK_NONBLOCK)
	 *     → 기존 cfd가 있으면 닫고 새 것으로 (baseball 재시작 대비)
	 *  2. cfd >= 0 이면 recv(cfd, buf, BB_MSG_MAX, 0)를 EAGAIN이 날 때까지 반복
	 *     (static char buf[BB_MSG_MAX], 0 이하면 close(cfd), cfd = -1)
	 *     MSG_READY : sc->mode = SC_WAIT, sc->seq = seq
	 *     MSG_HIT   : sc->hit = m->hit, sc->pitch/err_ms/clicks 복사, sc->seq = seq,
	 *                 sc->mode = SC_HIT (파울이어도 궤적을 보여준다), sc->done_sent = 0,
	 *                 sc->t_start = GetTime(), sc->anim_len_s = scene_anim_len(&sc->hit),
	 *                 그리고 바로 net_send_anim_len(seq, anim_len_s * 1000)
	 *     MSG_MISS  : sc->mode = SC_MISS, sc->miss = m->result, sc->seq = seq, t_start
	 */
}
