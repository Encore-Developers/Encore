#pragma once
#include <deque>
#include <functional>
#include <mutex>
#include <semaphore>
#include <thread>
#include <vector>

class ThreadPool {
    std::string name;
    std::vector<std::thread> threads;
    std::deque<std::function<void()>> tasks;
    std::mutex tasksMutex;
    std::counting_semaphore<999999> tasksSem;
    unsigned int threadCount;
    volatile bool shutdown = false;
    bool waitsForShutdown = true;

    void ThreadRun();

public:
    ThreadPool(unsigned int threadCount, std::string  name = "Thread Pool Member");
    void SubmitTask(std::function<void()> task);
    void Detach();

    ~ThreadPool();
};
