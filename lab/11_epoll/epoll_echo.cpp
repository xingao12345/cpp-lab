// ═══════════════════════════════════════════════════════════════════
// epoll 回显服务器（单线程，单进程）
//
// 架构：Reactor 模式
//   · 一个线程
//   · 一个 epoll 实例
//   · 主循环 epoll_wait 等事件
//   · 事件来了就分发处理（accept / read / 回写）
//
// 这就是 MiniLSM 网络层的骨架 —— 先跑通单线程版本，
// 之后再加上线程池（你昨天写的那个）就是完整的高并发服务器。
// ═══════════════════════════════════════════════════════════════════
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <iostream>
#include <string>

namespace {

constexpr int kPort        = 9527;
constexpr int kMaxEvents   = 64;
constexpr int kBufferSize  = 4096;

// 把 fd 设为非阻塞（epoll 的 ET 模式必须配合非阻塞；LT 模式也建议）
bool set_nonblocking(int fd) {
    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0) return false;
    return ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

}  // namespace

int main() {
    std::cout << std::unitbuf;   // 每条输出立即 flush，避免被信号杀死时丢日志
    // ═══════════════════════════════════════════════════════════
    // ① 创建监听 socket（已给出，不需要改）
    // ═══════════════════════════════════════════════════════════
    int listen_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        std::cerr << "socket 失败: " << std::strerror(errno) << "\n";
        return 1;
    }

    int yes = 1;
    // SO_REUSEADDR：让服务器重启时不必等 TIME_WAIT 结束
    ::setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   // 127.0.0.1
    addr.sin_port        = htons(kPort);

    if (::bind(listen_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        std::cerr << "bind 失败: " << std::strerror(errno) << "\n";
        ::close(listen_fd);
        return 1;
    }
    if (::listen(listen_fd, SOMAXCONN) < 0) {
        std::cerr << "listen 失败: " << std::strerror(errno) << "\n";
        ::close(listen_fd);
        return 1;
    }

    set_nonblocking(listen_fd);

    std::cout << "[server] 监听 127.0.0.1:" << kPort << "\n";
    std::cout << "[server] 另开终端测试：  nc 127.0.0.1 " << kPort << "\n";
    std::cout << "[server] 输入任意文字回车，应该原样回显；Ctrl+D 断开\n\n";

    // ═══════════════════════════════════════════════════════════
    // ② 创建 epoll 实例（已给出）
    // ═══════════════════════════════════════════════════════════
    int epfd = ::epoll_create1(0);
    if (epfd < 0) {
        std::cerr << "epoll_create1 失败: " << std::strerror(errno) << "\n";
        ::close(listen_fd);
        return 1;
    }

    // ───────────────────────────────────────────────────────────
    // ★★★ 任务 1：把 listen_fd 注册进 epoll ★★★
    //
    //  epoll_event ev{};
    //  ev.events   = EPOLLIN;              // 关注"可读"（新连接到达）
    //  ev.data.fd  = listen_fd;            // 事件回调时用它识别是哪个 fd
    //  epoll_ctl(epfd, EPOLL_CTL_ADD, listen_fd, &ev);
    //  检查返回值，失败要报错退出
    // ───────────────────────────────────────────────────────────
    // TODO 1
    epoll_event ev{};
    ev.events=EPOLLIN;
    ev.data.fd=listen_fd;
    epoll_ctl(epfd,EPOLL_CTL_ADD,listen_fd,&ev);

    // ═══════════════════════════════════════════════════════════
    // ③ 事件循环
    // ═══════════════════════════════════════════════════════════
    epoll_event events[kMaxEvents];
    char        buf[kBufferSize];
    int         conn_count = 0;

    while (true) {
        // timeout = -1 表示永久阻塞，直到有事件
        int n = ::epoll_wait(epfd, events, kMaxEvents, -1);
        if (n < 0) {
            if (errno == EINTR) continue;          // 被信号打断，重试
            std::cerr << "epoll_wait 失败: " << std::strerror(errno) << "\n";
            break;
        }

        for (int i = 0; i < n; ++i) {
            int fd = events[i].data.fd;

            // ─────────────────────────────────────────────────
            // 分支 A：监听 fd 就绪 → 有新连接
            // ─────────────────────────────────────────────────
            if (fd == listen_fd) {
                // ─────────────────────────────────────────────
                // ★★★ 任务 2：接受新连接并注册进 epoll ★★★
                //
                //  while (true) {
                //      int conn = accept(listen_fd, nullptr, nullptr);
                //      if (conn < 0) {
                //          if (errno == EAGAIN || errno == EWOULDBLOCK) break;  // 没有更多连接了
                //          break;
                //      }
                //      set_nonblocking(conn);
                //      epoll_event cev{};
                //      cev.events  = EPOLLIN;      // 关注"可读"
                //      cev.data.fd = conn;
                //      epoll_ctl(epfd, EPOLL_CTL_ADD, conn, &cev);
                //      std::cout << "[server] 新连接 fd=" << conn << "  当前 " << (++conn_count) << " 个\n";
                //  }
                // ─────────────────────────────────────────────
                // TODO 2
               while(1){
                int conn=accept(listen_fd,nullptr,nullptr);
                if(conn<0){
                    if(errno==EAGAIN||errno==EWOULDBLOCK)break;
                    break;
                }
                set_nonblocking(conn);
                epoll_event cev{};
                cev.events=EPOLLIN|EPOLLET;//边缘触发模式
                cev.data.fd=conn;
                epoll_ctl(epfd,EPOLL_CTL_ADD,conn,&cev);
                std::cout << "[server] 新连接 fd=" << conn << "  当前 " << (++conn_count) << " 个\n";
               }
                continue;
            }

            // ─────────────────────────────────────────────────
            // 分支 B：连接 fd 就绪 → 有数据可读（或对端关闭）
            // ─────────────────────────────────────────────────
            if (events[i].events & EPOLLIN) {
                const bool is_et = (events[i].events & EPOLLET) != 0;
                (void)is_et;

                // ─────────────────────────────────────────────
                // ★★★ 任务 3：读数据并回显 ★★★
                //
                //  循环读（ET 模式下必须读到 EAGAIN 为止）：
                //  while (true) {
                //      ssize_t r = ::read(fd, buf, sizeof(buf));
                //      if (r > 0) {
                //          // 回写：echo
                //          ssize_t w = ::write(fd, buf, static_cast<size_t>(r));
                //          (void)w;   // 简化：忽略短写
                //          continue;  // 继续读，直到读完
                //      }
                //      if (r == 0) {
                //          // 对端关闭 → 清理
                //          break;
                //      }
                //      if (errno == EAGAIN || errno == EWOULDBLOCK) {
                //          // 数据读完了（非阻塞的正常返回）→ 退出内层循环
                //          break;
                //      }
                //      // 其他错误 → 清理
                //      break;
                //  }
                //
                //  清理动作（关闭连接时）：
                //    epoll_ctl(epfd, EPOLL_CTL_DEL, fd, nullptr);
                //    ::close(fd);
                //    std::cout << "[server] 连接关闭 fd=" << fd << "\n";
                //    --conn_count;
                // ─────────────────────────────────────────────
                // TODO 3
                bool close_conn=false;
                while(true){
                    ssize_t r=read(fd,buf,sizeof(buf));
                    if(r>0){
                    ssize_t w=write(fd,buf,r);
                    (void)w;
                        continue;
                    }
                    if(r==0){
                        close_conn=true;
                        break;
                    }
                    if(r<0){
                        if(errno==EAGAIN)break;
                        close_conn=true;
                        break;
                    }
                }
                if(close_conn){
                    epoll_ctl(epfd,EPOLL_CTL_DEL,fd,nullptr);
                    close(fd);
                     std::cout << "[server] 连接关闭 fd=" << fd << "\n";
                    conn_count--;
                }
            }
        }
    }

    ::close(epfd);
    ::close(listen_fd);
    return 0;
}
