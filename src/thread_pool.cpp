#include "thread_pool.h"
#include <iostream>

ThreadPool::ThreadPool(std::size_t thread_count, std::size_t capacity): capacity_(capacity), stop_(false) {
    // 线程数为 0，不启动
    if (thread_count <= 0) {
        throw std::invalid_argument("thread counts must greater than 0");
    }
    
    // 任务队列容量为 0，不启动
    if (capacity <= 0) {
        throw std::invalid_argument("capacity must greater than 0");
    }
    
    // 构造 thread_count 个工作线程
    for (std::size_t i = 0; i < thread_count; i++) {
        workers_.emplace_back([this]() {
            std::function<void()> task;

            // worker 不断尝试取任务
            while (true) {
                {
                    std::unique_lock<std::mutex> lock(mutex_);

                    // wait() 会暂时释放 lock
                    not_empty_cv_.wait(lock, 
                        [this]() {
                            return stop_ || !tasks_.empty(); 
                        }
                    );
                    
                    // stop_ = true，如果 tasks_还有任务，要执行完
                    // tasks_.empty() = true，还能保证后面不会对空 tasks_ 操作
                    if (stop_ && tasks_.empty()) {
                        return;
                    }

                    // 用 move() 符合"把任务从队列交给 worker"的语义
                    task = std::move(tasks_.front());
                    tasks_.pop();

                    // 执行中任务数量增加
                    active_tasks_++;
                }

                // notify 一个提交线程
                not_full_cv_.notify_one();

                // lock 外执行
                try {
                    task();
                } catch(const std::exception& e) {
                    // 不要让 worker 线程因为漏异常而崩溃
                    std::cerr << "worker caught unexpected exception: " << e.what() << std::endl;
                }

                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    // 执行完毕
                    active_tasks_--;

                    // 通知线程池进入空闲状态
                    if (tasks_.empty() && active_tasks_ == 0) {
                        idle_cv_.notify_all();
                    }
                }
            }
        });
    }
}

ThreadPool::~ThreadPool() {
    shutdown();
}

void ThreadPool::wait_all() {
    {
        std::unique_lock<std::mutex> lock(mutex_);

        // 等待线程池进入空闲状态
        idle_cv_.wait(lock,
            [this]() {
                return tasks_.empty() && active_tasks_ == 0;
            }
        );
    }
}

bool ThreadPool::wait_all_for(std::chrono::milliseconds duration) {
    {
        std::unique_lock<std::mutex> lock(mutex_);

        // 等待线程池进入空闲状态
        idle_cv_.wait_for(lock,
            duration,
            [this]() {
                // 超时会退出
                return tasks_.empty() && active_tasks_ == 0;
            }
        );

        if (tasks_.empty() && active_tasks_ == 0) {
            return true;
        }

        return false;
    }
}

void ThreadPool::shutdown() {
    // 修改 stop_
    {
        // 主线程拿 lock
        std::lock_guard<std::mutex> lock(mutex_);

        // 如果已经关闭，直接返回
        if (stop_) {
            return;
        }
        stop_ = true;
    }

    // notify 所有等待的 worker 线程
    not_empty_cv_.notify_all();

    // notify 提交任务线程
    not_full_cv_.notify_all();

    // 主线程等待所有 worker 线程结束
    for (std::thread& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}
