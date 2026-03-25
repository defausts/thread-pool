# C++17 Thread Pool

一个基于 C++17 实现的固定大小线程池练习项目

当前版本重点实现了线程池核心的并发能力：
- worker 线程复用
- 有界任务队列调度
  * 队列满时阻塞提交方，等待空位
- `submit() + future` 异步结果获取
- `wait_all()` / `wait_all_for()` 同步等待
- `shutdown()` 优雅关闭

## 当前支持
- 支持构造时指定有界任务队列容量
- 支持提交不同参数、不同返回值的任务
- 支持队列满时阻塞 `submit()`，直到出现空位
- 支持通过 `std::future` 获取任务返回值或异常
- 支持等待线程池当前任务全部完成
- 支持限时等待线程池空闲
- 支持关闭后拒绝新任务；若有 `submit()` 正在等待，则会被唤醒并抛出异常
- 支持析构时执行完队列中的剩余任务
- 支持使用 CMake + CTest 进行构建与测试

## 核心接口

### `submit()`
- 作用：提交一个异步任务，返回对应的 `future`；若任务队列已满，阻塞并等待提交
- 语义：任务会被包装成统一的无参任务放入队列，由 worker 异步执行
- 返回值：`std::future<T>`，调用方通过 `get()` 获取返回值或异常

### `wait_all()`
- 作用：阻塞当前线程，直到线程池进入空闲状态
- 空闲状态含义：
  - 任务队列为空
  - 没有 worker 正在执行任务
- 注意：`wait_all()` 不会关闭线程池，返回后仍然可以继续提交任务

### `wait_all_for(duration)`
- 作用：限时等待线程池空闲
- 返回值：
  - `true`：在线程池空闲前没有超时
  - `false`：超过给定时间仍未空闲
- 注意：`wait_all_for()` 也不会关闭线程池

### `shutdown()`
- 作用：显式关闭线程池
- 语义：
  - 关闭后不再接受新任务
  - 队列中已有任务会继续执行
  - 所有 worker 退出后，线程池生命周期结束

## 实现要点
- 使用 `std::vector<std::thread>` 管理固定数量的 worker 线程
- 使用 `std::queue<std::function<void()>>` 维护统一任务队列
- 使用 `std::mutex + std::condition_variable` 实现生产者——消费者同步
- 使用 `std::packaged_task + std::future` 传递任务返回值与异常
- 使用 `active_tasks_ + idle_cv_` 实现 `wait_all()` 和 `wait_all_for()` 的等待语义

## 关闭与异常语义

### 关闭语义
- 线程池关闭后不再接收新任务
- 任务队列已满时，`submit()` 会阻塞等待空位，而不是立即失败
- `wait_all()` / `wait_all_for()` 只负责等待，不负责关闭线程池
- 析构函数内部会调用 `shutdown()`

### 异常语义
- `submit()` 提交的任务，其异常会由 `future.get()` 重新抛给调用方
- worker 最外层异常处理只承担兜底保护职责，避免线程因未处理异常直接终止

## 构建与测试

### 构建
```bash
cmake -S . -B build
cmake --build build
```

### 运行测试
```bash
cd build
ctest --output-on-failure
```

## 最小示例
```cpp
#include "thread_pool.h"
#include <chrono>
#include <iostream>

int main() {
    ThreadPool pool(4);

    auto result = pool.submit([](int a, int b) {
        return a + b;
    }, 1, 2);

    std::cout << result.get() << std::endl; // 3

    pool.submit([]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    });

    pool.wait_all();
    pool.shutdown();
}
```

## 当前测试覆盖
- 关闭后拒绝提交
- 关闭后继续执行剩余任务
- 多任务完整性
- `submit()` 无参返回值
- `submit()` 带参返回值
- `submit()` 异常传播
- `wait_all()` 同步点语义
- `wait_all()` 后继续提交任务
- `wait_all_for()` 按时完成
- `wait_all_for()` 超时返回
- 有界队列满时阻塞，出现空位后继续提交
- `shutdown()` 会唤醒阻塞中的 `submit()`，并按关闭语义抛出异常

## 当前限制
- 固定大小线程池，不支持动态扩容
- 不支持任务优先级
- 不支持任务取消
- `wait_all()` / `wait_all_for()` 等待线程池空闲，不是某个任务组

## Q&A

### 为什么 `submit()` 不能直接返回任务结果？
- `submit()` 的语义是"提交任务 + 返回未来结果句柄"
- 线程池是异步执行模型，调用方在提交当下通常拿不到即时结果

### 为什么 worker 线程不能直接把异常 throw 给主线程？
- 主线程和 worker 线程不共享同一个调用栈
- 跨线程异常不能像同步函数调用那样直接传播

### 为什么线程池内部最好保持统一的无参任务模型？
- 如果队列中直接放不同签名、不同参数的任务，内部执行模型会变复杂
- 更合理的做法是在提交阶段先把"函数 + 参数"封装好，再统一进入任务队列

### 为什么这里使用 `packaged_task`？
- 它可以自动把返回值或异常写入共享状态
- 调用方只需要通过 `future` 获取结果，不需要线程池手工维护结果回传
