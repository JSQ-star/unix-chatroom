#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>

static int sockfd = -1;
static volatile sig_atomic_t stopped = 0;

/* 接收线程：持续读取服务器消息并打印 */
static void *recv_loop(void *arg)
{
    (void)arg;
    char buf[4096];
    ssize_t n;
    while (!stopped) {
        n = recv(sockfd, buf, sizeof(buf) - 1, 0);
        if (n == 0) break;
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        buf[n] = 0;
        printf("%s", buf);
        fflush(stdout);
    }
    stopped = 1;
    printf("\n[与服务器断开连接]\n");
    fflush(stdout);
    return NULL;
}

/* 心跳线程：定时发送 PING，服务器回 PONG（心跳机制） */
static void *heartbeat_loop(void *arg)
{
    (void)arg;
    while (!stopped) {
        sleep(15);
        if (stopped) break;
        if (writen(sockfd, "PING\n", 5) < 0) break;
    }
    return NULL;
}

int main(int argc, char **argv)
{
    const char *host = argc > 1 ? argv[1] : "127.0.0.1";
    int port         = argc > 2 ? atoi(argv[2]) : 9090;

    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) err_exit("socket");

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);
    if (inet_pton(AF_INET, host, &addr.sin_addr) <= 0) err_exit("inet_pton");

    if (connect(sockfd, (struct sockaddr *)&addr, sizeof(addr)) < 0) err_exit("connect");

    pthread_t recv_thr, hb_thr;
    pthread_create(&recv_thr, NULL, recv_loop, NULL);
    pthread_create(&hb_thr, NULL, heartbeat_loop, NULL);

    printf("已连接 %s:%d，输入「/login 昵称」登录，/list 查看在线，/file 文件名 下载，/quit 退出\n",
           host, port);
    fflush(stdout);

    char line[4096];
    while (!stopped && fgets(line, sizeof(line), stdin) != NULL) {
        if (writen(sockfd, line, strlen(line)) < 0) {
            log_msg("发送失败");
            break;
        }
        if (strcmp(line, "/quit\n") == 0) break;
    }

    stopped = 1;
    shutdown(sockfd, SHUT_RDWR);
    pthread_join(recv_thr, NULL);
    pthread_join(hb_thr, NULL);
    close(sockfd);
    return 0;
}
