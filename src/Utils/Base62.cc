#include "Base62.h"

/**
 * @brief 将 64 位无符号整数编码为 Base62 字符串
 * 
 * 算法原理：通过不断取模 62 获取当前位的字符索引，
 * 然后将数值除以 62，直到数值变为 0。
 * 由于取模得到的是最低位，需要将字符拼接到结果字符串的前面。
 * 
 * @param num 待编码的 64 位无符号整数
 * @return Base62 编码后的字符串
 */
std::string Base62::base62_encode(uint64_t num)
{
    // 特殊情况：输入为 0 直接返回 "0"
    if (num == 0)
        return "0";

    // 预分配最大容量（64位最大需要 11 位 Base62）
    std::string res{};
    res.reserve(11);

    // 循环取模获取每一位
    while (num > 0)
    {
        // 计算当前位的索引（0-61）
        const size_t idx = static_cast<size_t>(num % 62);
        // 将字符拼接到结果前面
        res = BASE62[idx] + res;
        // 右移一位（除以 62）
        num /= 62;
    }

    return res;
}

/**
 * @brief 将 Base62 字符串解码为 64 位无符号整数
 * 
 * 算法原理：从左到右遍历字符串，每一位乘以 62 的幂次累加。
 * 例如 "abc" = a*62^2 + b*62 + c
 * 
 * @param str Base62 编码的字符串
 * @return 解码后的整数，如果解码失败返回 std::nullopt
 */
std::optional<uint64_t> Base62::base62_decode(const std::string &str)
{
    // 空字符串直接返回失败
    if (str.empty())
        return std::nullopt;

    uint64_t res = 0;
    for (char c : str)
    {
        uint64_t val;
        // 根据字符类型计算其对应的数值
        if (c >= '0' && c <= '9')
        {
            val = c - '0';
        }
        else if (c >= 'a' && c <= 'z')
        {
            val = c - 'a' + 10;
        }
        else if (c >= 'A' && c <= 'Z')
        {
            val = c - 'A' + 36;
        }
        else
        {
            // 非法字符，返回失败
            return std::nullopt;
        }

        // 溢出检测：在执行 res * 62 + val 前判断是否会溢出
        // 变形公式：res > (UINT64_MAX - val) / 62 时会溢出
        if (res > (UINT64_MAX - val) / 62)
            return std::nullopt;

        // 累加计算：res = res * 62 + val
        res = res * 62 + val;
    }
    return res;
}