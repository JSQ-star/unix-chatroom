#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>
#include <sys/types.h>

/* 把 fd 设为非阻塞（用于 epoll 异步网络模型） */
void set_nonblocking(int fd);

/* 同步可靠读写：循环读到/写满 n 字节为止（同步网络代码） */
ssize_t readn(int fd, void *buf, size_t n);
ssize_t writen(int fd, const void *buf, size_t n);

/* 带时间戳的日志 */
void log_msg(const char *fmt, ...);

/* 打印错误并退出 */
void err_exit(const char *msg);

#endif /* UTIL_H */
