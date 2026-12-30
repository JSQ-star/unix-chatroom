#include "server.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

/*
 * prefork 模型：
 *  - 父进程创建监听套接字，预派生 nproc 个子进程（进程池）；
 *  - 每个子进程内部启动 epoll + 线程池 + 连接池；
 *  - 父进程监控子进程，退出后自动重启替补，保持进程池规模。
 *
 * 用法：./chat_server [port] [进程数] [线程数] [连接池大小] [心跳超时秒]
 */
int main(int argc, char **argv)
{
    const char *port    = argc > 1 ? argv[1] : "9090";
    int nproc           = argc > 2 ? atoi(argv[2]) : 1;
    int nthreads        = argc > 3 ? atoi(argv[3]) : 4;
    int pool_size       = argc > 4 ? atoi(argv[4]) : 64;
    int idle_sec        = argc > 5 ? atoi(argv[5]) : 120;

    signal(SIGPIPE, SIG_IGN);   /* 避免写已关闭套接字时被 SIGPIPE 杀死 */

    int listen_fd = tcp_listen(port);
    log_msg("主进程启动，端口 %s，预派生 %d 个子进程，每进程 %d 线程",
            port, nproc, nthreads);

    pid_t *children = (pid_t *)calloc((size_t)nproc, sizeof(pid_t));

    for (int i = 0; i < nproc; i++) {
        pid_t pid = fork();
        if (pid == 0) {
            /* 子进程：进入服务主循环 */
            server_loop(listen_fd, nthreads, pool_size, idle_sec);
            exit(EXIT_SUCCESS);
        }
        children[i] = pid;
    }

    /* 父进程：等待子进程退出并重启替补，维持进程池 */
    for (;;) {
        int status;
        pid_t w = waitpid(-1, &status, 0);
        if (w < 0) break;
        log_msg("子进程 %d 异常退出，重启替补进程", w);

        pid_t pid = fork();
        if (pid == 0) {
            server_loop(listen_fd, nthreads, pool_size, idle_sec);
            exit(EXIT_SUCCESS);
        }
    }

    free(children);
    close(listen_fd);
    return 0;
}
