#pragma once

#include <string>
#include <cstdint>
#include <optional>
#include <array>

/**
 * @brief Base62 编码/解码工具类
 * 
 * Base62 是一种使用 62 个字符的编码方式（0-9, a-z, A-Z），
 * 常用于将大整数转换为短字符串，适用于 URL 短链接、ID 加密等场景。
 */
namespace Base62
{
    /**
     * @brief Base62 字符集
     * 
     * 包含 62 个字符：数字(0-9)、小写字母(a-z)、大写字母(A-Z)
     * 索引 0-9 对应 '0'-'9'
     * 索引 10-35 对应 'a'-'z'
     * 索引 36-61 对应 'A'-'Z'
     */
    constexpr std::array<char, 62> BASE62 = {
        '0', '1', '2', '3', '4', '5', '6', '7', '8', '9',
        'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
        'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z'};

    /**
     * @brief 将 64 位无符号整数编码为 Base62 字符串
     * 
     * @param num 待编码的 64 位无符号整数
     * @return Base62 编码后的字符串
     * @note 当输入为 0 时，返回字符串 "0"
     */
    std::string base62_encode(uint64_t num);

    /**
     * @brief 将 Base62 字符串解码为 64 位无符号整数
     * 
     * @param str Base62 编码的字符串
     * @return 解码后的整数，如果解码失败（空字符串、非法字符、溢出）返回 std::nullopt
     */
    std::optional<uint64_t> base62_decode(const std::string &str);
}