#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

class ThreadPool {
public:
    // 构造函数
    explicit ThreadPool(std::size_t thread_count, std::size_t capacity=3);

    // 析构函数
    ~ThreadPool();

    // 提交任务
    template <typename F, typename... Args>
    auto submit(F&& f, Args&&... args) -> std::future<std::invoke_result_t<F, Args...>> {
        using return_type = std::invoke_result_t<F, Args...>;

        // make_shared 将任务放在堆上，确保任务提交后不会被提前销毁
        auto task = std::make_shared<std::packaged_task<return_type()>>([f = std::forward<F>(f), args = std::make_tuple(std::forward<Args>(args)...)]() mutable {
            return std::apply([&f](auto&... args) {
                return std::invoke(std::move(f), std::move(args)...);
            }, args);
        });

        // 建立 future
        std::future<return_type> result = task -> get_future();

        {
            // 与 worker 取任务互斥
            std::unique_lock<std::mutex> lock(mutex_);

            // 线程池停止运行时，也停止等待
            not_full_cv_.wait(lock,
                [this](){
                    return stop_ || tasks_.size() < capacity_;
                }
            );

            if (stop_) {
                throw std::runtime_error("线程池已关闭，不再接收新任务");
            }

            // 进入任务队列
            // 按值捕获 task，它是 shared_ptr
            enqueue([task]() {
                (*task)();
            });
        }

        return result;
    }

    // 等待当前批次任务执行完毕
    void wait_all();

    // 限时等待
    // 单位使用微秒
    bool wait_all_for(std::chrono::milliseconds duration);

    // 显式关闭线程池
    void shutdown();

private:
    // 工作线程集合
    std::vector<std::thread> workers_;

    // 任务队列
    // 队列中的每个元素都是一个无参数、无返回值的任务
    std::queue<std::function<void()>> tasks_;

    // 互斥锁
    std::mutex mutex_;

    // 条件变量
    // 用于让 worker 在队列为空时等待新任务
    std::condition_variable not_empty_cv_;

    // 执行中任务数
    std::size_t active_tasks_ = 0;

    // 有界任务队列允许缓存的最大待执行任务数
    std::size_t capacity_;

    // 条件变量
    // 用于等待线程池进入空闲状态
    std::condition_variable idle_cv_;

    // 条件变量
    // 用于在有界队列满时等待空位
    std::condition_variable not_full_cv_;

    // 停止标志
    // 不再接收新任务，并在剩余任务执行完后让工作线程退出
    bool stop_;

    // 进入任务队列
    template <typename F>
    void enqueue(F&& task) {
        // 完美转发
        tasks_.emplace(std::forward<F>(task));

        // notify 一个等待的 worker 线程
        not_empty_cv_.notify_one();
    }
};
