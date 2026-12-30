#include "chat.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <sys/sendfile.h>
#include <sys/stat.h>

static conn_pool_t   *g_pool;
static threadpool_t  *g_tp;
static int            g_epfd;
static pthread_mutex_t g_online_lock;

static const char *FILE_DIR = "sample_files";

void chat_init(conn_pool_t *pool, threadpool_t *tp, int epoll_fd)
{
    g_pool = pool;
    g_tp = tp;
    g_epfd = epoll_fd;
    pthread_mutex_init(&g_online_lock, NULL);
}

static void send_msg(conn_t *c, const char *msg)
{
    if (!c || c->fd < 0) return;
    if (writen(c->fd, msg, strlen(msg)) < 0) {
        c->closed = 1;
    }
}

void chat_close_conn(conn_t *c)
{
    if (!c) return;
    epoll_ctl(g_epfd, EPOLL_CTL_DEL, c->fd, NULL);
    log_msg("关闭连接 fd=%d（%s）", c->fd, c->has_name ? c->name : "未命名");
    conn_pool_release(c);
}

/* 使用 sendfile 实现零拷贝文件下载 */
static void send_file(conn_t *c, const char *fname)
{
    const char *slash = strrchr(fname, '/');
    if (slash) fname = slash + 1;            /* 去掉目录，防止路径穿越 */

    char base[128];
    strncpy(base, fname, sizeof(base) - 1);
    base[sizeof(base) - 1] = 0;

    char path[256];
    snprintf(path, sizeof(path), "%s/%s", FILE_DIR, base);

    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        send_msg(c, "文件不存在\n");
        return;
    }

    struct stat st;
    if (fstat(fd, &st) < 0) {
        close(fd);
        send_msg(c, "无法读取文件\n");
        return;
    }

    char head[256];
    snprintf(head, sizeof(head), "FILE %s %ld\n", base, (long)st.st_size);
    if (writen(c->fd, head, strlen(head)) < 0) {
        close(fd);
        c->closed = 1;
        return;
    }

    off_t off = 0;
    ssize_t s;
    while (off < st.st_size &&
           (s = sendfile(c->fd, fd, &off, (size_t)(st.st_size - off))) > 0) {
        /* sendfile 零拷贝循环发送 */
    }
    close(fd);
    send_msg(c, "文件发送完毕\n");
}

void chat_broadcast(conn_t *sender, const char *msg)
{
    pthread_mutex_lock(&g_online_lock);
    for (int i = 0; i < g_pool->total; i++) {
        conn_t *o = &g_pool->conns[i];
        if (o->fd < 0 || o->closed || o == sender) continue;
        if (writen(o->fd, msg, strlen(msg)) < 0) {
            o->closed = 1;
        }
    }
    pthread_mutex_unlock(&g_online_lock);
}

static void online_list(conn_t *c)
{
    char buf[CONN_BUF_LEN];
    int off = snprintf(buf, sizeof(buf), "在线成员：");
    pthread_mutex_lock(&g_online_lock);
    for (int i = 0; i < g_pool->total; i++) {
        conn_t *o = &g_pool->conns[i];
        if (o->fd >= 0 && o->has_name && !o->closed) {
            off += snprintf(buf + off, sizeof(buf) - off, " %s", o->name);
        }
    }
    pthread_mutex_unlock(&g_online_lock);
    strncat(buf, "\n", sizeof(buf) - strlen(buf) - 1);
    send_msg(c, buf);
}

static void process_line(conn_t *c, char *line)
{
    char *p = line + strlen(line);
    while (p > line && (p[-1] == '\r' || p[-1] == ' ')) { *(--p) = 0; }
    if (line[0] == 0) return;

    /* 心跳：收到 PING 回复 PONG */
    if (strcmp(line, "PING") == 0) {
        c->last_active = time(NULL);
        send_msg(c, "PONG\n");
        return;
    }

    if (strncmp(line, "/login ", 7) == 0) {
        char *name = line + 7;
        while (*name == ' ') name++;
        strncpy(c->name, name, CONN_NAME_LEN - 1);
        c->name[CONN_NAME_LEN - 1] = 0;
        c->has_name = 1;

        char welcome[512];
        snprintf(welcome, sizeof(welcome), "欢迎进入聊天室，%s！\n", c->name);
        send_msg(c, welcome);

        char join[512];
        snprintf(join, sizeof(join), "*** %s 加入了聊天室 ***\n", c->name);
        chat_broadcast(c, join);
        return;
    }

    if (strcmp(line, "/list") == 0) {
        online_list(c);
        return;
    }

    if (strncmp(line, "/file ", 6) == 0) {
        send_file(c, line + 6);
        return;
    }

    if (strcmp(line, "/quit") == 0) {
        chat_close_conn(c);
        return;
    }

    if (!c->has_name) {
        send_msg(c, "请先使用「/login 昵称」登录\n");
        return;
    }

    char msg[CONN_BUF_LEN];
    snprintf(msg, sizeof(msg), "[%s] %s\n", c->name, line);
    chat_broadcast(c, msg);
}

void chat_handle_conn(conn_t *c)
{
    if (!c || c->fd < 0 || c->closed) return;

    char tmp[CONN_BUF_LEN];
    ssize_t n = recv(c->fd, tmp, sizeof(tmp), 0);

    if (n == 0) { chat_close_conn(c); return; }
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) { c->busy = 0; return; }
        chat_close_conn(c);
        return;
    }

    c->last_active = time(NULL);

    int space = CONN_BUF_LEN - c->recv_len - 1;
    if (n > space) n = space;
    memcpy(c->recv_buf + c->recv_len, tmp, (size_t)n);
    c->recv_len += (int)n;
    c->recv_buf[c->recv_len] = 0;

    char *start = c->recv_buf;
    char *nl;
    while ((nl = strchr(start, '\n')) != NULL) {
        *nl = 0;
        char line[CONN_BUF_LEN];
        strncpy(line, start, sizeof(line) - 1);
        line[sizeof(line) - 1] = 0;

        process_line(c, line);
        if (c->closed) return;          /* 处理过程中连接已被关闭 */
        start = nl + 1;
    }

    int rem = (int)strlen(start);
    memmove(c->recv_buf, start, (size_t)rem);
    c->recv_len = rem;
    c->recv_buf[rem] = 0;

    c->busy = 0;
}

void chat_check_idle(conn_pool_t *pool, int idle_sec)
{
    time_t now = time(NULL);
    pthread_mutex_lock(&g_online_lock);
    for (int i = 0; i < pool->total; i++) {
        conn_t *c = &pool->conns[i];
        if (c->fd < 0 || c->closed || c->busy) continue;
        if (now - c->last_active > idle_sec) {
            c->closed = 1;
            epoll_ctl(g_epfd, EPOLL_CTL_DEL, c->fd, NULL);
            log_msg("心跳超时，回收 fd=%d（%s）", c->fd, c->has_name ? c->name : "未命名");
            conn_pool_release(c);
        }
    }
    pthread_mutex_unlock(&g_online_lock);
}
