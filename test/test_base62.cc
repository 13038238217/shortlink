/**
 * @file test_base62.cc
 * @brief Base62 编解码单元测试
 *
 * 覆盖：
 *   1. 基础编码正确性（0、1、61、62 等边界值）
 *   2. 编码-解码 往返一致性
 *   3. 解码失败场景（空字符串、非法字符、溢出）
 *   4. 字符集完整性（62 个字符各出现一次）
 */

#include "test/test_framework.h"
#include "Utils/Base62.h"
#include <cstdint>
#include <string>
#include <climits>

// ==================== 基础编码测试 ====================

TEST_CASE(base62_encode_zero)
{
    CHECK_EQ(Base62::base62_encode(0), "0");
    return true;
}

TEST_CASE(base62_encode_one)
{
    CHECK_EQ(Base62::base62_encode(1), "1");
    return true;
}

TEST_CASE(base62_encode_ten)
{
    CHECK_EQ(Base62::base62_encode(10), "a");
    return true;
}

TEST_CASE(base62_encode_35)
{
    CHECK_EQ(Base62::base62_encode(35), "z");
    return true;
}

TEST_CASE(base62_encode_36)
{
    CHECK_EQ(Base62::base62_encode(36), "A");
    return true;
}

TEST_CASE(base62_encode_61)
{
    CHECK_EQ(Base62::base62_encode(61), "Z");
    return true;
}

TEST_CASE(base62_encode_62)
{
    CHECK_EQ(Base62::base62_encode(62), "10");
    return true;
}

TEST_CASE(base62_encode_3844)
{
    CHECK_EQ(Base62::base62_encode(3844), "100");
    return true;
}

TEST_CASE(base62_encode_max_uint64)
{
    std::string result = Base62::base62_encode(UINT64_MAX);
    CHECK(!result.empty());
    CHECK(result.size() >= 10);
    return true;
}

// ==================== 往返一致性测试 ====================

TEST_CASE(base62_roundtrip_zero)
{
    auto encoded = Base62::base62_encode(0);
    auto decoded = Base62::base62_decode(encoded);
    CHECK(decoded.has_value());
    CHECK_EQ(decoded.value(), 0ULL);
    return true;
}

TEST_CASE(base62_roundtrip_small)
{
    for (uint64_t i = 0; i < 1000; i++)
    {
        auto encoded = Base62::base62_encode(i);
        auto decoded = Base62::base62_decode(encoded);
        CHECK(decoded.has_value());
        CHECK_EQ(decoded.value(), i);
    }
    return true;
}

TEST_CASE(base62_roundtrip_large)
{
    uint64_t testValues[] = {
        1000000ULL,
        9999999999ULL,
        123456789012345ULL,
        UINT64_MAX / 2,
        UINT64_MAX - 1,
        UINT64_MAX};
    for (uint64_t val : testValues)
    {
        auto encoded = Base62::base62_encode(val);
        auto decoded = Base62::base62_decode(encoded);
        CHECK(decoded.has_value());
        CHECK_EQ(decoded.value(), val);
    }
    return true;
}

TEST_CASE(base62_roundtrip_random)
{
    uint64_t seeds[] = {42, 137, 2024, 65535, 123456789};
    for (uint64_t seed : seeds)
    {
        uint64_t val = seed;
        for (int i = 0; i < 100; i++)
        {
            val = val * 1103515245 + 12345;
            auto encoded = Base62::base62_encode(val);
            auto decoded = Base62::base62_decode(encoded);
            CHECK(decoded.has_value());
            CHECK_EQ(decoded.value(), val);
        }
    }
    return true;
}

// ==================== 解码失败场景 ====================

TEST_CASE(base62_decode_empty_string)
{
    auto result = Base62::base62_decode("");
    CHECK(!result.has_value());
    return true;
}

TEST_CASE(base62_decode_invalid_char_dollar)
{
    auto result = Base62::base62_decode("abc$def");
    CHECK(!result.has_value());
    return true;
}

TEST_CASE(base62_decode_invalid_char_dash)
{
    auto result = Base62::base62_decode("hello-world");
    CHECK(!result.has_value());
    return true;
}

TEST_CASE(base62_decode_invalid_char_space)
{
    auto result = Base62::base62_decode("abc def");
    CHECK(!result.has_value());
    return true;
}

TEST_CASE(base62_decode_overflow)
{
    std::string huge = Base62::base62_encode(UINT64_MAX);
    huge += "0";
    auto result = Base62::base62_decode(huge);
    CHECK(!result.has_value());
    return true;
}

// ==================== 字符集完整性测试 ====================

TEST_CASE(base62_charset_completeness)
{
    for (uint64_t i = 0; i < 62; i++)
    {
        std::string encoded = Base62::base62_encode(i);
        CHECK_EQ(encoded.size(), 1ULL);
        char c = encoded[0];
        bool valid = (c >= '0' && c <= '9') ||
                     (c >= 'a' && c <= 'z') ||
                     (c >= 'A' && c <= 'Z');
        CHECK(valid);
    }
    return true;
}

TEST_CASE(base62_charset_order)
{
    CHECK_EQ(Base62::base62_encode(0), std::string("0"));
    CHECK_EQ(Base62::base62_encode(9), std::string("9"));
    CHECK_EQ(Base62::base62_encode(10), std::string("a"));
    CHECK_EQ(Base62::base62_encode(35), std::string("z"));
    CHECK_EQ(Base62::base62_encode(36), std::string("A"));
    CHECK_EQ(Base62::base62_encode(61), std::string("Z"));
    return true;
}

// ==================== 注册函数 ====================

void register_base62_tests()
{
    // 由 AutoRegister 自动完成，此函数仅用于触发编译链接
}