// ═══════════════════════════════════════════════════════════════════
// 线程池 ThreadPool —— 生产者消费者模式的标准实现
//
// 结构：
//   · 一个任务队列（std::queue<std::function<void()>>）
//   · 一把互斥锁保护队列（std::mutex）
//   · 一个条件变量通知工作线程（std::condition_variable）
//   · N 个工作线程，循环地"取任务 → 执行"
//
// 这是 MiniLSM 网络层的核心组件：epoll 收到连接后把任务丢进池子，
// 由工作线程处理，主线程继续 epoll_wait。
// ═══════════════════════════════════════════════════════════════════
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <iostream>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>
class ThreadPool {
public:
    explicit ThreadPool(std::size_t n) {
        for (std::size_t i = 0; i < n; ++i) {
            workers_.emplace_back([this] { worker_loop(); });
        }
    }
    ThreadPool(const ThreadPool&)            = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    // ── 关闭协议（这段已经写好，但你需要理解它）──
    //   ① 加锁设置 stop_ = true
    //   ② notify_all 唤醒所有等待的线程（它们会检查 stop_ 并退出）
    //   ③ join 等所有线程真正结束
    //   ⚠️ 顺序不能变：先 set 再 notify，否则线程可能永远等下去
    ~ThreadPool() {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            stop_ = true;
        }
        cv_.notify_all();
        for (auto& t : workers_) {
            if (t.joinable()) t.join();
        }
    }
    // ───────────────────────────────────────────────────────────
    // ★★★ 任务 1：submit —— 提交任务 ★★★
    //
    //  ① 把 task 移进 tasks_ 队列（要加锁！）
    //  ② 解锁后 notify_one() 唤醒一个工作线程
    //
    //  ⚠️ notify 要放在【解锁之后】或【临界区最后】：
    //     在持锁时 notify，被唤醒的线程会立刻尝试拿锁，然后又阻塞，
    //     这叫"惊群"式的无效唤醒，影响性能。
    // ───────────────────────────────────────────────────────────
    void submit(std::function<void()> task) {
        // TODO
        {
       std::unique_lock<std::mutex> lock(mtx_);
       tasks_.emplace(std::move(task));
        }
        cv_.notify_one();
    }
private:
    // ───────────────────────────────────────────────────────────
    // ★★★ 任务 2：worker_loop —— 工作线程主循环 ★★★
    //
    //  无限循环：
    //    ① 加锁，用 unique_lock（因为 cv_.wait 需要能解锁/加锁）
    //    ② cv_.wait(lk, 谓词)  —— 谓词为 false 时阻塞，true 时继续
    //       谓词写法： stop_ || !tasks_.empty()
    //       ⚠️ 必须用带谓词的版本，不能用裸 wait()（会虚假唤醒）
    //    ③ 出循环后判断：if (stop_ && tasks_.empty()) return;
    //       —— 关闭时要把剩下的任务做完再退出
    //    ④ 从队列取出任务（std::move），pop 掉
    //    ⑤ 解锁（离开作用域），执行任务
    //
    //  ⚠️ 任务必须在【锁外】执行！
    //     持锁执行任务会让整个线程池退化成串行。
    // ───────────────────────────────────────────────────────────
    void worker_loop() {
        // TODO
        while(1){
            std::unique_lock<std::mutex> lock(mtx_);
            cv_.wait(lock,[this]{
            return !tasks_.empty()||stop_;
            });
            if(stop_&&tasks_.empty()){
                return;
            }
            std::function<void()> task=std::move(tasks_.front());
            tasks_.pop();
            mtx_.unlock();
            task();
        }
    }
    std::vector<std::thread>          workers_;
    std::queue<std::function<void()>> tasks_;
    std::mutex                        mtx_;
    std::condition_variable           cv_;
    bool                              stop_ = false;
};
// ═══════════════════════════════════════════════════════════════════
int main() {
    std::cout << "══════ 测试 1：所有任务都执行 ══════\n";
    {
        constexpr int kTasks = 100;
        std::atomic<int> done{0};
        {
            ThreadPool pool(4);
            for (int i = 0; i < kTasks; ++i) {
                pool.submit([&done] {
                    ++done;
                    std::this_thread::sleep_for(std::chrono::microseconds(100));
                });
            }
        }   // 析构时会把剩下的任务执行完再退出
        std::cout << "完成 " << done.load() << " / " << kTasks << " 个任务   ← 应为 100\n";
    }
    std::cout << "\n══════ 测试 2：并行加速 ══════\n";
    {
        constexpr int kTasks = 40;
        constexpr int kSleepMs = 5;      // 每个任务睡 5ms
        auto bench = [](std::size_t threads) {
            std::atomic<int> done{0};
            auto t0 = std::chrono::steady_clock::now();
            {
                ThreadPool pool(threads);
                for (int i = 0; i < kTasks; ++i) {
                    pool.submit([&done] {
                        ++done;
                        std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    });
                }
            }
            auto t1 = std::chrono::steady_clock::now();
            return std::chrono::duration<double, std::milli>(t1 - t0).count();
        };
        double one  = bench(1);
        double four = bench(4);
        std::cout << kTasks << " 个任务（每个睡 " << kSleepMs << "ms）\n";
        std::cout << "  1 个线程: " << one  << " ms\n";
        std::cout << "  4 个线程: " << four << " ms   ← 应接近 1/4\n";
        if (four > 0.0001) std::cout << "  加速比  : " << (one / four) << " x\n";
    }
    std::cout << "\n══════ 测试 3：数据竞争（不加锁会丢数据）══════\n";
    {
        constexpr int kThreads = 4;
        constexpr int kPerThread = 200000;
        int counter = 0;                       // ⚠️ 普通 int，无保护
        std::vector<std::thread> ts;
        for (int i = 0; i < kThreads; ++i) {
            ts.emplace_back([&counter] {
                for (int j = 0; j < kPerThread; ++j) ++counter;
            });
        }
        for (auto& t : ts) t.join();
        const int expected = kThreads * kPerThread;
        std::cout << "期望 counter = " << expected << "\n";
        std::cout << "实际 counter = " << counter << "\n";
        if (counter != expected) {
            std::cout << "丢了 " << (expected - counter) << " 次自增   ← 数据竞争！\n";
        } else {
            std::cout << "这次碰巧没丢（竞争有随机性，多跑几次）\n";
        }
        std::cout << "原因：++counter 是【读-改-写】三步，不是原子操作\n";
    }
    std::cout << "\n══════ 测试 4：加锁之后 ══════\n";
    {
        constexpr int kThreads = 4;
        constexpr int kPerThread = 200000;
        int counter = 0;
        std::mutex m;
        std::vector<std::thread> ts;
        for (int i = 0; i < kThreads; ++i) {
            ts.emplace_back([&counter, &m] {
                for (int j = 0; j < kPerThread; ++j) {
                    std::lock_guard<std::mutex> lk(m);
                    ++counter;
                }
            });
        }
        for (auto& t : ts) t.join();
        const int expected = kThreads * kPerThread;
        std::cout << "期望 " << expected << "  实际 " << counter
                  << "   " << (counter == expected ? "✓ 一致" : "✗ 仍有问题") << "\n";
        std::cout << "代价：每次自增都要加锁解锁，比无锁慢很多（下一步可以学原子操作）\n";
    }
    std::cout << "\n全部测试完成\n";
    return 0;
}