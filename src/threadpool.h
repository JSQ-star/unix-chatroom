#ifndef THREADPOOL_H
#define THREADPOOL_H

#include <pthread.h>
#include "connpool.h"

/* 工作线程处理单个会话的回调类型 */
typedef void (*task_handler)(conn_t *c);

typedef struct {
    pthread_mutex_t  lock;
    pthread_cond_t   cond;        /* 任务队列非空信号 */
    pthread_cond_t   not_full;     /* 任务队列未满信号 */
    task_handler     handler;
    conn_t         **queue;
    int              cap;
    int              head;
    int              tail;
    int              count;
    pthread_t       *threads;
    int              nthreads;
    int              shutdown;
} threadpool_t;

int  thpool_init(threadpool_t *pool, int nthreads, int qcap, task_handler handler);
int  thpool_submit(threadpool_t *pool, conn_t *c);
void thpool_destroy(threadpool_t *pool);

#endif /* THREADPOOL_H */
