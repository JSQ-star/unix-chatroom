#include "server.h"
#include "chat.h"
#include "threadpool.h"
#include "connpool.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define MAX_EVENTS 1024

static conn_pool_t  g_pool;
static threadpool_t g_tp;

int tcp_listen(const char *port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) err_exit("socket");

    int opt = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((unsigned short)atoi(port));

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) err_exit("bind");
    if (listen(fd, 128) < 0) err_exit("listen");
    return fd;
}

void server_loop(int listen_fd, int nthreads, int pool_size, int idle_sec)
{
    int epfd = epoll_create1(EPOLL_CLOEXEC);
    if (epfd < 0) err_exit("epoll_create1");

    if (conn_pool_init(&g_pool, pool_size) < 0) err_exit("conn_pool_init");
    if (thpool_init(&g_tp, nthreads, 128, chat_handle_conn) < 0) err_exit("thpool_init");
    chat_init(&g_pool, &g_tp, epfd);

    set_nonblocking(listen_fd);

    struct epoll_event ev;
    ev.events = EPOLLIN;
    ev.data.ptr = (void *)(intptr_t)listen_fd;
    epoll_ctl(epfd, EPOLL_CTL_ADD, listen_fd, &ev);

    log_msg("服务进程就绪，监听端口 fd=%d，工作线程=%d，连接池=%d",
            listen_fd, nthreads, pool_size);

    struct epoll_event events[MAX_EVENTS];
    for (;;) {
        /* 1 秒超时返回一次，用于心跳空闲扫描 */
        int n = epoll_wait(epfd, events, MAX_EVENTS, 1000);
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }

        for (int i = 0; i < n; i++) {
            int lfd = (int)(intptr_t)events[i].data.ptr;

            if (lfd == listen_fd) {
                /* 接受所有待处理的新连接 */
                for (;;) {
                    struct sockaddr_in cli;
                    socklen_t len = sizeof(cli);
                    int cfd = accept4(listen_fd, (struct sockaddr *)&cli, &len,
                                      SOCK_NONBLOCK | SOCK_CLOEXEC);
                    if (cfd < 0) break;

                    conn_t *c = conn_pool_acquire(&g_pool);
                    c->fd = cfd;
                    set_nonblocking(cfd);
                    log_msg("子进程 pid=%d 接受新连接 fd=%d", getpid(), cfd);

                    struct epoll_event cev;
                    cev.events = EPOLLIN | EPOLLRDHUP;
                    cev.data.ptr = c;
                    epoll_ctl(epfd, EPOLL_CTL_ADD, cfd, &cev);

                    c->busy = 1;
                    thpool_submit(&g_tp, c);
                }
                continue;
            }

            conn_t *c = (conn_t *)events[i].data.ptr;
            uint32_t e = events[i].events;

            if (e & (EPOLLERR | EPOLLHUP)) {
                chat_close_conn(c);
                continue;
            }
            if (e & EPOLLRDHUP && !(e & EPOLLIN)) {
                chat_close_conn(c);
                continue;
            }
            if (c->busy) continue;   /* 正在被工作线程处理，跳过避免重复入队 */

            c->busy = 1;
            thpool_submit(&g_tp, c);
        }

        chat_check_idle(&g_pool, idle_sec);
    }

    thpool_destroy(&g_tp);
    conn_pool_destroy(&g_pool);
    close(epfd);
}
