#include "threadpool.h"
#include "util.h"

#include <stdlib.h>
#include <string.h>

static void *worker_loop(void *arg)
{
    threadpool_t *pool = (threadpool_t *)arg;

    for (;;) {
        pthread_mutex_lock(&pool->lock);
        while (!pool->shutdown && pool->count == 0) {
            pthread_cond_wait(&pool->cond, &pool->lock);
        }
        if (pool->shutdown) {
            pthread_mutex_unlock(&pool->lock);
            break;
        }

        conn_t *c = pool->queue[pool->head];
        pool->head = (pool->head + 1) % pool->cap;
        pool->count--;
        pthread_cond_signal(&pool->not_full);
        pthread_mutex_unlock(&pool->lock);

        if (pool->handler) {
            pool->handler(c);
        }
    }
    return NULL;
}

int thpool_init(threadpool_t *pool, int nthreads, int qcap, task_handler handler)
{
    if (nthreads <= 0) nthreads = 4;
    if (qcap <= 0) qcap = 128;

    pool->handler = handler;
    pool->nthreads = nthreads;
    pool->cap = qcap;
    pool->head = 0;
    pool->tail = 0;
    pool->count = 0;
    pool->shutdown = 0;

    pthread_mutex_init(&pool->lock, NULL);
    pthread_cond_init(&pool->cond, NULL);
    pthread_cond_init(&pool->not_full, NULL);

    pool->queue = (conn_t **)calloc((size_t)qcap, sizeof(conn_t *));
    pool->threads = (pthread_t *)calloc((size_t)nthreads, sizeof(pthread_t));
    if (!pool->queue || !pool->threads) return -1;

    for (int i = 0; i < nthreads; i++) {
        if (pthread_create(&pool->threads[i], NULL, worker_loop, pool) != 0) {
            return -1;
        }
    }
    return 0;
}

int thpool_submit(threadpool_t *pool, conn_t *c)
{
    pthread_mutex_lock(&pool->lock);

    /* 队列满则等待，直到有工作线程取走任务 */
    while (!pool->shutdown && pool->count == pool->cap) {
        pthread_cond_wait(&pool->not_full, &pool->lock);
    }
    if (pool->shutdown) {
        pthread_mutex_unlock(&pool->lock);
        return -1;
    }

    pool->queue[pool->tail] = c;
    pool->tail = (pool->tail + 1) % pool->cap;
    pool->count++;
    pthread_cond_signal(&pool->cond);

    pthread_mutex_unlock(&pool->lock);
    return 0;
}

void thpool_destroy(threadpool_t *pool)
{
    pthread_mutex_lock(&pool->lock);
    pool->shutdown = 1;
    pthread_cond_broadcast(&pool->cond);
    pthread_mutex_unlock(&pool->lock);

    for (int i = 0; i < pool->nthreads; i++) {
        pthread_join(pool->threads[i], NULL);
    }

    free(pool->queue);
    free(pool->threads);
    pthread_mutex_destroy(&pool->lock);
    pthread_cond_destroy(&pool->cond);
    pthread_cond_destroy(&pool->not_full);
    pool->queue = NULL;
    pool->threads = NULL;
}
