#include "thread_pool.h"
#include <assert.h>
#include <chrono>
#include <future>
#include <iostream>
#include <thread>

int main() {
    // 关闭后拒绝提交
    {
        try {
            std::cout << "post-shutdown submission rejection Test" << std::endl;
            std::size_t counter = 0;
            ThreadPool pool(3);
            pool.shutdown();
            pool.submit([&counter]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                counter++;
            });
            assert(false);
        } catch(const std::runtime_error& e) {
            std::cout << e.what() << std::endl;
            std::cout << "test passed ✅" << std::endl;
        }
    }

    // 关闭后继续执行剩余任务
    {
        std::cout << "graceful shutdown with pending tasks Test" << std::endl;
        std::size_t counter = 0;
        ThreadPool pool(3);
        std::mutex mutex;
        for (std::size_t i = 0; i < 10; i++) {
            pool.submit([&mutex, &counter]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    counter++;
                }
            });
        }
        pool.shutdown();
        assert(counter == 10);
        std::cout << "test passed ✅" << std::endl;
    }

    {
        std::cout << "multi-task integrity Test" << std::endl;
        std::size_t counter = 0;
        ThreadPool pool(3);
        std::mutex mutex;
        // 1000 个任务
        for (std::size_t i = 0; i < 1000; i++) {
            pool.submit([&mutex, &counter]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    counter++;
                }
            });
        }
        pool.shutdown();
        assert(counter == 1000);
        std::cout << "test passed ✅" << std::endl;
    }

    // 无参 submit
    {
        std::cout << "submit without params Test" << std::endl;
        ThreadPool pool(3);
        auto result = pool.submit([]() {
            return 42;
        });
        assert(result.get() == 42);
        std::cout << "test passed ✅" << std::endl;
    }

    // 带参 submit
    {
        std::cout << "submit with params Test" << std::endl;
        ThreadPool pool(3);
        auto result = pool.submit([](int a, int b) {
            return a + b;
        }, 1, 2);
        assert(result.get() == 3);
        std::cout << "test passed ✅" << std::endl;
    }

    // submit 容错
    {
        std::cout << "submit fault tolerance Test" << std::endl;
        ThreadPool pool(3);
        auto result = pool.submit([]() {
            throw std::runtime_error("submit fault");
        });
        try {
            result.get();
            std::cout << "test failed ❌" << std::endl;
            assert(false);
        } catch (const std::runtime_error& e) {
            std::cerr << e.what() << std::endl;
            std::cout << "test passed ✅" << std::endl;
        }
    }

    // wait_all 同步点功能
    {
        std::cout << "wait_all sync Test" << std::endl;
        std::size_t counter = 0;
        ThreadPool pool(3);
        std::mutex mutex;
        for (std::size_t i = 0; i < 10; i++) {
            pool.submit([&mutex, &counter]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    counter++;
                }
            });
        }
        pool.wait_all();
        assert(counter == 10);
        std::cout << "test passed ✅" << std::endl;
    }

    // wait_all 等待功能
    {
        std::cout << "wait_all wait Test" << std::endl;
        std::size_t counter = 0;
        ThreadPool pool(3);
        std::mutex mutex;
        for (std::size_t i = 0; i < 10; i++) {
            pool.submit([&mutex, &counter]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    counter++;
                }
            });
        }
        pool.wait_all();
        assert(counter == 10);
        // 新的一批任务
        for (std::size_t i = 0; i < 10; i++) {
            pool.submit([&mutex, &counter]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    counter++;
                }
            });
        }
        pool.wait_all();
        assert(counter == 20);
        std::cout << "test passed ✅" << std::endl;
    }

    // wait_all_for 按时完成
    {
        std::cout << "wait_all_for on-time Test" << std::endl;
        std::size_t counter = 0;
        ThreadPool pool(3);
        std::mutex mutex;
        for (std::size_t i = 0; i < 10; i++) {
            pool.submit([&mutex, &counter]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    counter++;
                }
            });
        }
        assert(pool.wait_all_for(std::chrono::milliseconds(10000)) == true);
        std::cout << "test passed ✅" << std::endl;
    }

    // wait_all_for 超时退出
    {
        std::cout << "wait_all_for timeout Test" << std::endl;
        std::size_t counter = 0;
        ThreadPool pool(3);
        std::mutex mutex;
        for (std::size_t i = 0; i < 10; i++) {
            pool.submit([&mutex, &counter]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    counter++;
                }
            });
        }
        assert(pool.wait_all_for(std::chrono::milliseconds(100)) == false);
        std::cout << "test passed ✅" << std::endl;
    }

    // 有界队列满时阻塞，出现空位后继续提交
    {
        std::cout << "bounded queue block and resume Test" << std::endl;

        ThreadPool pool(1, 1);

        // 控制第一个任务什么时候结束
        std::promise<void> gate;
        std::shared_future<void> gate_future = gate.get_future().share();

        // 观察第三次 submit 是否已经返回
        std::promise<void> submit_done;
        std::future<void> submit_done_future = submit_done.get_future();

        // 第一个任务
        // 占住唯一 worker
        pool.submit([gate_future]() {
            gate_future.wait();
        });

        // 第二个任务
        // 占住唯一队列位置
        pool.submit([]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        });

        // 第三个 submit
        // 此时应该阻塞，因为 worker 正在执行第一个任务，且队列里已经有第二个任务
        std::thread submitter([&]() {
            pool.submit([]() {});
            submit_done.set_value();
        });

        std::this_thread::sleep_for(std::chrono::milliseconds(100));

        // 第三次 submit 不应该已经返回
        assert(submit_done_future.wait_for(std::chrono::milliseconds(100)) != std::future_status::ready);

        // 让 worker 能继续取走第二个任务
        gate.set_value();

        // 第三次 submit 应该可以继续
        assert(submit_done_future.wait_for(std::chrono::milliseconds(500)) == std::future_status::ready);

        submitter.join();
        pool.shutdown();

        std::cout << "test passed ✅" << std::endl;
    }

    // shutdown 后，等待 submit 的任务抛出异常
    {
        std::cout << "post-shutdown notify blocked-submit Test" << std::endl;

        ThreadPool pool(1, 1);

        // 控制第一个任务什么时候结束
        std::promise<void> gate;
        std::shared_future<void> gate_future = gate.get_future().share();

        // 观察第三次 submit 是否已经返回
        std::promise<void> submit_done;
        std::future<void> submit_done_future = submit_done.get_future();

        // 第一个任务
        // 占住唯一 worker
        pool.submit([gate_future]() {
            gate_future.wait();
        });

        // 第二个任务
        // 占住唯一队列位置
        pool.submit([]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        });

        // 第三个 submit
        // 此时应该阻塞，因为 worker 正在执行第一个任务，且队列里已经有第二个任务
        std::thread submitter([&]() {
            try {
                pool.submit([]() {});
                submit_done.set_value();
            } catch (...) {
                // 写入 future
                submit_done.set_exception(std::current_exception());
            }
        });

        // 先保证第三次 submit 已被堵塞
        assert(submit_done_future.wait_for(std::chrono::milliseconds(100)) != std::future_status::ready);

        // stopper 调用 shutdown()，被阻塞
        std::thread stopper([&]() {
            pool.shutdown();
        });

        gate.set_value();

        try {
            submit_done_future.get();
            assert(false);
        } catch (std::runtime_error& e) {
            // submit 抛异常
            std::cerr << e.what() << std::endl;
        }

        submitter.join();
        stopper.join();

        std::cout << "test passed ✅" << std::endl;
    }
}
