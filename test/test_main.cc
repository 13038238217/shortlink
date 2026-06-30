/**
 * @file test_main.cc
 * @brief 单元测试入口
 *
 * 简易测试框架，不依赖第三方测试库，保持零额外依赖。
 * 每个测试用例返回 true 表示通过，false 表示失败。
 */

#include "test/test_framework.h"

// 全局变量定义
int g_passed = 0;
int g_failed = 0;
int g_total = 0;

std::vector<TestCase> &getTestRegistry()
{
    static std::vector<TestCase> tests;
    return tests;
}

extern void register_base62_tests();
extern void register_router_tests();

int main()
{
    register_base62_tests();
    register_router_tests();

    std::cout << "\n========================================" << std::endl;
    std::cout << "  短链接系统 单元测试" << std::endl;
    std::cout << "========================================\n" << std::endl;

    for (const auto &tc : getTestRegistry())
    {
        g_total++;
        std::cout << "[" << g_total << "] " << tc.name << " ... " << std::flush;

        auto start = std::chrono::steady_clock::now();
        bool ok = tc.func();
        auto end = std::chrono::steady_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();

        if (ok)
        {
            g_passed++;
            std::cout << "PASSED (" << ms << "ms)" << std::endl;
        }
        else
        {
            g_failed++;
            std::cout << "FAILED (" << ms << "ms)" << std::endl;
        }
    }

    std::cout << "\n========================================" << std::endl;
    std::cout << "  结果: " << g_passed << "/" << g_total << " 通过";
    if (g_failed > 0)
    {
        std::cout << ", " << g_failed << " 失败";
    }
    std::cout << std::endl;
    std::cout << "========================================" << std::endl;

    return g_failed > 0 ? 1 : 0;
}