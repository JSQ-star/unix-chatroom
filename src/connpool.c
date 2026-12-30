#include "connpool.h"
#include "util.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

int conn_pool_init(conn_pool_t *pool, int max)
{
    if (max <= 0) max = 64;
    pool->total = max;
    pool->used = 0;
    pool->free_list = NULL;
    pool->conns = (conn_t *)calloc((size_t)max, sizeof(conn_t));
    if (!pool->conns) return -1;

    pthread_mutex_init(&pool->lock, NULL);
    pthread_cond_init(&pool->cond, NULL);

    for (int i = 0; i < max; i++) {
        conn_t *c = &pool->conns[i];
        c->fd = -1;
        c->pool = pool;
        c->next_free = pool->free_list;
        pool->free_list = c;
    }
    return 0;
}

conn_t *conn_pool_acquire(conn_pool_t *pool)
{
    pthread_mutex_lock(&pool->lock);

    /* 池满则阻塞等待，直到有会话被归还（条件变量同步） */
    while (pool->free_list == NULL) {
        pthread_cond_wait(&pool->cond, &pool->lock);
    }

    conn_t *c = pool->free_list;
    pool->free_list = c->next_free;
    pool->used++;

    memset(c->name, 0, sizeof(c->name));
    c->has_name = 0;
    c->recv_len = 0;
    c->busy = 1;
    c->closed = 0;
    c->last_active = time(NULL);

    pthread_mutex_unlock(&pool->lock);
    return c;
}

void conn_pool_release(conn_t *c)
{
    if (!c || !c->pool) return;
    conn_pool_t *pool = c->pool;

    pthread_mutex_lock(&pool->lock);

    if (c->fd >= 0) {
        close(c->fd);
        c->fd = -1;
    }
    c->has_name = 0;
    c->recv_len = 0;
    c->busy = 0;
    c->closed = 0;
    c->next_free = pool->free_list;
    pool->free_list = c;
    pool->used--;

    /* 唤醒正在等待空闲会话的线程 */
    pthread_cond_signal(&pool->cond);
    pthread_mutex_unlock(&pool->lock);
}

void conn_pool_foreach(conn_pool_t *pool, conn_visit_fn fn, void *arg)
{
    pthread_mutex_lock(&pool->lock);
    for (int i = 0; i < pool->total; i++) {
        conn_t *c = &pool->conns[i];
        if (c->fd >= 0 && !c->closed && !c->busy) {
            fn(c, arg);
        }
    }
    pthread_mutex_unlock(&pool->lock);
}

void conn_pool_destroy(conn_pool_t *pool)
{
    if (!pool) return;
    free(pool->conns);
    pthread_mutex_destroy(&pool->lock);
    pthread_cond_destroy(&pool->cond);
    pool->conns = NULL;
    pool->free_list = NULL;
}
