#ifndef SERVER_H
#define SERVER_H

/* 创建并监听 TCP 套接字，返回监听 fd */
int tcp_listen(const char *port);

/* 子进程内的主循环：epoll 多路复用 + 线程池 + 连接池 */
void server_loop(int listen_fd, int nthreads, int pool_size, int idle_sec);

#endif /* SERVER_H */
