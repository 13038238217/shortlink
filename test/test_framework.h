#pragma once

#include <iostream>
#include <string>
#include <vector>
#include <functional>
#include <chrono>

// ==================== 共享全局变量（在 test_main.cc 中定义） ====================

extern int g_passed;
extern int g_failed;
extern int g_total;

struct TestCase
{
    std::string name;
    std::function<bool()> func;
};

// 返回全局唯一的测试注册表
std::vector<TestCase> &getTestRegistry();

struct AutoRegister
{
    AutoRegister(const std::string &name, std::function<bool()> func)
    {
        getTestRegistry().push_back({name, std::move(func)});
    }
};

#define TEST_CASE(name)                                                       \
    static bool test_##name();                                                \
    static AutoRegister _ar_##name(#name, test_##name);                       \
    static bool test_##name()

#define CHECK(expr)                                                           \
    do {                                                                      \
        if (!(expr)) {                                                        \
            std::cerr << "  FAIL: " << __FILE__ << ":" << __LINE__            \
                      << "  CHECK(" << #expr << ") failed" << std::endl;      \
            return false;                                                     \
        }                                                                     \
    } while (0)

#define CHECK_EQ(a, b)                                                        \
    do {                                                                      \
        if ((a) != (b)) {                                                     \
            std::cerr << "  FAIL: " << __FILE__ << ":" << __LINE__            \
                      << "  CHECK_EQ(" << #a << ", " << #b << ")"             \
                      << "  left=" << (a) << "  right=" << (b) << std::endl;  \
            return false;                                                     \
        }                                                                     \
    } while (0)