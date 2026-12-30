#ifndef CHAT_H
#define CHAT_H

#include "connpool.h"
#include "threadpool.h"

/* 模块初始化：保存连接池、线程池、epoll fd 等全局引用 */
void chat_init(conn_pool_t *pool, threadpool_t *tp, int epoll_fd);

/* 工作线程入口：处理一个会话当前可读的数据（命令 / 聊天 / 心跳 / 文件传输） */
void chat_handle_conn(conn_t *c);

/* 向除发送者外的所有在线会话广播消息 */
void chat_broadcast(conn_t *sender, const char *msg);

/* 扫描并关闭超过 idle_sec 秒未活跃的会话（心跳超时回收） */
void chat_check_idle(conn_pool_t *pool, int idle_sec);

/* 关闭并归还一个会话（供 epoll 错误/挂断事件调用） */
void chat_close_conn(conn_t *c);

#endif /* CHAT_H */
