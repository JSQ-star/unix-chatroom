# UNIX 聊天室大作业

## 一、选题

基于 UNIX/POSIX 接口的**多线程 + 进程池 + 连接池 + epoll 聊天室**（TCP 网络程序）。

服务端采用 prefork 预派生模型：主进程预派生 worker 子进程，子进程内运行 epoll 事件循环与线程池；连接对象由连接池统一管理；客户端命令支持登录、公屏聊天、在线列表、文件下载、心跳与退出。

## 二、目录结构

```
unix-chatroom/
├── Makefile                 # 编译规则（gcc -pthread）
├── README.md
├── sample_files/
│   └── welcome.txt          # 供 /file 下载的示例文件
├── docs/
│   └── 自评表.md            # 特征自评表（含代码链接、视频时间点）
└── src/
    ├── main.c               # 主进程：prefork 预派生 + 崩溃重启替补
    ├── server.c / server.h  # epoll 事件循环、连接接入、心跳超时扫描
    ├── chat.c / chat.h      # 会话处理、命令解析、广播、sendfile 文件传输
    ├── threadpool.c / .h    # 线程池（任务队列 + 条件变量 + 工作线程）
    ├── connpool.c / .h      # 连接池（预分配会话对象 + 互斥锁 + 条件变量）
    ├── util.c / util.h      # 非阻塞设置、可靠读写、日志、错误退出
    └── client.c             # 客户端（接收线程 + 心跳线程）
```

## 三、编译与运行

### 1. 编译

```bash
make
```

产物：`chat_server`（服务端）、`chat_client`（客户端）。

清理：

```bash
make clean
```

### 2. 启动服务端

```bash
./chat_server [端口] [进程数] [线程数] [连接池大小] [心跳超时秒]
```

默认参数：端口 `9090`，进程数 `1`，线程数 `4`，连接池 `64`，心跳超时 `120` 秒。

示例（演示心跳回收时可把超时调小，如 10 秒）：

```bash
./chat_server 9090 1 4 64 10
```

### 3. 启动客户端

另开终端：

```bash
./chat_client [服务器地址] [端口]
```

默认 `127.0.0.1 9090`。多开几个终端即可模拟多人聊天。

### 4. 客户端命令

| 命令 | 说明 |
| --- | --- |
| `/login 昵称` | 登录进入聊天室 |
| `/list` | 查看当前在线成员 |
| `/file 文件名` | 从服务端 `sample_files/` 下载文件（sendfile 零拷贝） |
| `/quit` | 退出聊天室 |
| 其他文本 | 作为公屏消息广播给其他在线成员 |
| `PING` | 心跳报文，服务端回 `PONG`（客户端心跳线程每 15 秒自动发送） |

## 四、功能特征对照（对应评分表）

| 序号 | 等级 | 类别 | 要求 | 实现 | 代码位置 |
| --- | --- | --- | --- | --- | --- |
| 1 | 及格 | 基础要求 | UNIX 系统下可编译运行 | ✅ | `Makefile` |
| 2 | 中 | 多线程 | 代码中包含多线程部分 | ✅ | `threadpool.c` worker_loop；`client.c` recv_loop / heartbeat_loop |
| 3 | 中 | 多进程 | 代码中包含多进程部分 | ✅ | `main.c` fork 预派生；`server.c` server_loop 子进程入口 |
| 4 | 中 | 网络编程 | 同步网络代码实现 | ✅ | `util.c` readn / writen 阻塞可靠读写 |
| 5 | 中 | 网络编程 | 异步网络代码实现 | ✅ | `server.c` epoll_create1 / epoll_wait / accept4 非阻塞 |
| 6 | 中 | 连接管理 | 连接池功能实现 | ✅ | `connpool.c` 预分配 conn_t 空闲链表 |
| 7 | 中 | 同步机制 | 使用锁（互斥锁、自旋锁等） | ✅ | `connpool.c` pool->lock；`chat.c` g_online_lock |
| 8 | 中 | 同步机制 | 使用条件变量 | ✅ | `connpool.c` cond；`threadpool.c` cond / not_full |
| 9 | 良 | 多线程优化 | 实现线程池 | ✅ | `threadpool.c` 任务队列 + 工作线程池 |
| 10 | 良 | 多进程优化 | 实现进程池 | ✅ | `main.c` 预派生 nproc + waitpid 崩溃重启替补 |
| 11 | 良 | 功能增强 | 图形界面（ncurses、Qt 等） | ❌ | 当前为终端 CLI，可作为后续扩展 |
| 12 | 良 | 功能增强 | 延时代码（模拟延迟、心跳机制等） | ✅ | `client.c` heartbeat_loop；`chat.c` PING→PONG + 空闲超时回收 |
| 13 | 良 | 连接池优化 | 考虑同步机制（线程安全设计） | ✅ | `connpool.c` acquire / release / foreach 均加锁 |
| 14 | 良 | 连接池优化 | 考虑互斥机制（避免竞态条件） | ✅ | `connpool.c` busy 标志 + 互斥锁，防止同一会话重复入队 |
| 15 | 优 | 高级特性 | 使用 sendfile 实现零拷贝传输 | ✅ | `chat.c` send_file() |
| 16 | 优 | 高级特性 | 使用 epoll 实现高效 I/O 多路复用 | ✅ | `server.c` epoll 事件循环 |
| 17 | 优 | 高级特性 | 使用 prefork 模型（预派生子进程） | ✅ | `main.c` master 预派生 worker + 监控重启 |
| 18 | 优 | 综合设计 | 多模块结合（线程池 + 聊天室 + 连接池） | ✅ | epoll + 线程池 + 连接池 + 公屏广播 + sendfile |

## 五、提交步骤（按课程要求）

1. **代码上传**：将本目录推送到 <https://atomgit.com/> 新建仓库，把仓库地址填入 `docs/自评表.md` 的「代码链接」一栏。
2. **录制运行视频**：录屏展示服务端启动、多客户端登录、公屏聊天、在线列表、文件下载、心跳/超时回收等功能，并在自评表对应条目后标注特征出现的视频时间点。
3. **提交材料**：自评表（含代码链接）与运行视频一并提交作业平台。

## 六、运行环境

- Linux / UNIX（Ubuntu 22.04，gcc 11.4，POSIX 线程、epoll、sendfile）
- 编译依赖：`gcc`、`make`、`pthread`
