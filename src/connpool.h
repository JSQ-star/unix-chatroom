#ifndef CONNPOOL_H
#define CONNPOOL_H

#include <pthread.h>
#include <time.h>

#define CONN_NAME_LEN   32
#define CONN_BUF_LEN    4096

typedef struct conn_pool_s conn_pool_t;

/* 单个客户端会话（连接池中的一个对象） */
typedef struct conn_s {
    int              fd;                 /* 客户端 socket */
    char             name[CONN_NAME_LEN];/* 昵称 */
    int              has_name;            /* 是否已登录 */
    char             recv_buf[CONN_BUF_LEN];
    int              recv_len;
    time_t           last_active;        /* 最后活跃时间（心跳超时判定） */
    int              busy;                /* 正在被工作线程处理，防止重复入队（竞态保护） */
    int              closed;              /* 待关闭回收 */
    conn_pool_t     *pool;
    struct conn_s   *next_free;           /* 空闲链表节点 */
} conn_t;

/* 连接池：预分配会话对象，互斥锁 + 条件变量保证线程安全 */
struct conn_pool_s {
    pthread_mutex_t  lock;
    pthread_cond_t  cond;
    int              total;
    int              used;
    conn_t          *free_list;
    conn_t          *conns;
};

int       conn_pool_init(conn_pool_t *pool, int max);
conn_t   *conn_pool_acquire(conn_pool_t *pool); /* 取一个空闲会话，不足时阻塞等待 */
void      conn_pool_release(conn_t *c);         /* 归还会话到池中 */
void      conn_pool_destroy(conn_pool_t *pool);

/* 遍历池中所有会话（用于广播、空闲扫描），调用方需自行加锁或在池内回调 */
typedef void (*conn_visit_fn)(conn_t *c, void *arg);
void      conn_pool_foreach(conn_pool_t *pool, conn_visit_fn fn, void *arg);

#endif /* CONNPOOL_H */
