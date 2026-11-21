#include<iostream>
#include<thread>
#include<mutex>
#include<string>
#include<condition_variable>
#include<queue>
#include<functional>
#include<vector>
#include<chrono>
class Threadpool{
    public:
    Threadpool(int numThreads):stop(false){//构造函数，传入线程数量,stop初始为false，标示线程池刚开始不能就结束
    for(int i=0;i<numThreads;i++){
        threads.emplace_back([this]{//用emplace_back,lambda表达式，this为创建的Threadpool对象的地址
        while(1){//循环，线程不能中止
        std::unique_lock<std::mutex> lock(mtx);//加锁
        condition.wait(lock,[this]{
            return !tasks.empty()||stop;
        });
        if(stop&&tasks.empty()){//如果无任务了且线程池中止
            return;
        }
        std::function<void()> task(std::move(tasks.front()));//取队头的任务
        tasks.pop();//取走后pop掉
        lock.unlock();//解锁，使得其他线程可以取
        task();//完成任务
              }
        });
    }
    }
    Threadpool(const Threadpool&)=delete;
    Threadpool& operator=(const Threadpool)=delete;//禁用拷贝
    ~Threadpool(){
        {
            std::unique_lock<std::mutex> lock(mtx);//要先加锁，防止工作线程在检查完谓词和进入等待之间，被主线程插空修改了stop，以至于在发送唤醒信号后这个工作线程才进入睡眠
            stop=true;
        }
        condition.notify_all();//通知所有线程工作，把队列的任务取完
        for(auto &t : threads){//引用不会拷贝
        if(t.joinable())
        t.join();
        }
    }
    template<class F,class... Args> //任务函数参数是不确定的，用模板
    void enqueue(F &&f,Args&&...args){//加任务的函数
    std::function<void()> task=std::bind(std::forward<F>(f),std::forward<Args>(args)...);//通过bind把函数和它的参数绑定,用万能引用和完美转发保持值类别
    {
    std::unique_lock<std::mutex> lock(mtx);
    tasks.emplace(std::move(task));
    }
    condition.notify_one();

    }
    private:
    std::vector<std::thread> threads;//线程数组
    std::queue<std::function<void()>> tasks;//任务队列
    std::mutex mtx;//互斥锁
    std::condition_variable condition;//条件变量
    bool stop;//标记线程池是否中止
};
int main(){
    Threadpool pool(4);
    for(int i=0;i<10;i++){
        pool.enqueue([i]{
        std::cout<<"task:"<<i<<" is running"<<std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(1));
        });
    }
    return 0;
}