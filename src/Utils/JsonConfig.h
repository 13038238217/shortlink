#pragma once

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>
#include <fstream>
#include <filesystem>

using json = nlohmann::json;

/**
 * @brief JSON 配置文件读取工具类
 *
 * 采用单例模式，提供类型安全的配置值读取接口，支持点号分隔的路径访问（如 "database.host"）
 * 使用 nlohmann/json 库进行 JSON 解析
 */
class JsonConfig
{
public:
    /**
     * @brief 获取单例实例
     * @return JsonConfig& 单例引用
     */
    static JsonConfig &instance()
    {
        static JsonConfig inst;
        return inst;
    }

    // 禁止拷贝和移动
    JsonConfig(const JsonConfig &) = delete;
    JsonConfig &operator=(const JsonConfig &) = delete;
    JsonConfig(JsonConfig &&) = delete;
    JsonConfig &operator=(JsonConfig &&) = delete;

    /**
     * @brief 加载 JSON 配置文件
     * @param filePath 配置文件路径
     * @return true 加载成功，false 加载失败（可通过 getErrorMsg 获取错误信息）
     */
    inline bool load(const std::string &filePath);

    /**
     * @brief 检查配置是否已加载
     * @return true 已加载，false 未加载
     */
    inline bool isLoaded() const;

    /**
     * @brief 获取最后一次错误信息
     * @return 错误信息字符串
     */
    inline const std::string &getErrorMsg() const;

    /**
     * @brief 获取布尔值（可选返回）
     * @param path 配置项路径（支持点号分隔，如 "app.debug"）
     * @return std::optional<bool> 成功返回值，失败返回 nullopt
     */
    inline std::optional<bool> getBool(const std::string &) const;

    /**
     * @brief 获取整数值（可选返回）
     * @param path 配置项路径
     * @return std::optional<int> 成功返回值，失败返回 nullopt
     */
    inline std::optional<int> getInt(const std::string &) const;

    /**
     * @brief 获取无符号64位整数（可选返回）
     * @param path 配置项路径
     * @return std::optional<uint64_t> 成功返回值，失败返回 nullopt
     */
    inline std::optional<uint64_t> getUint64(const std::string &) const;

    /**
     * @brief 获取双精度浮点数（可选返回）
     * @param path 配置项路径
     * @return std::optional<double> 成功返回值，失败返回 nullopt
     */
    inline std::optional<double> getDouble(const std::string &) const;

    /**
     * @brief 获取字符串（可选返回）
     * @param path 配置项路径
     * @return std::optional<std::string> 成功返回值，失败返回 nullopt
     */
    inline std::optional<std::string> getString(const std::string &) const;

    /**
     * @brief 获取布尔值（带默认值）
     * @param path 配置项路径
     * @param defaultValue 默认值
     * @return 配置值或默认值
     */
    inline bool getBool(const std::string &, bool) const;

    /**
     * @brief 获取整数值（带默认值）
     * @param path 配置项路径
     * @param defaultValue 默认值
     * @return 配置值或默认值
     */
    inline int getInt(const std::string &, int) const;

    /**
     * @brief 获取无符号64位整数（带默认值）
     * @param path 配置项路径
     * @param defaultValue 默认值
     * @return 配置值或默认值
     */
    inline uint64_t getUint64(const std::string &, uint64_t) const;

    /**
     * @brief 获取双精度浮点数（带默认值）
     * @param path 配置项路径
     * @param defaultValue 默认值
     * @return 配置值或默认值
     */
    inline double getDouble(const std::string &, double) const;

    /**
     * @brief 获取字符串（带默认值）
     * @param path 配置项路径
     * @param defaultValue 默认值
     * @return 配置值或默认值
     */
    inline std::string getString(const std::string &, const std::string &) const;

    /**
     * @brief 获取数组（可选返回）
     * @tparam T 数组元素类型
     * @param path 配置项路径
     * @return std::optional<std::vector<T>> 成功返回数组，失败返回 nullopt
     */
    template <class T>
    std::optional<std::vector<T>> getArray(const std::string &path) const
    {
        if (!loaded_)
            return std::nullopt;
        try
        {
            json node = getNodeByPath(path);
            if (!node.is_array())
            {
                return std::nullopt;
            }
            std::vector<T> result;
            for (const auto &it : node)
            {
                result.push_back(it.get<T>());
            }
            return result;
        }
        catch (const std::exception &e)
        {
            errorMsg_ = "获取数组 [" + path + "] 失败：" + std::string(e.what());
            return std::nullopt;
        }
        catch (...)
        {
            errorMsg_ = "获取数组 [" + path + "] 失败：未知错误";
            return std::nullopt;
        }
    }

    /**
     * @brief 获取数组（带默认值）
     * @tparam T 数组元素类型
     * @param path 配置项路径
     * @param defaultValue 默认数组
     * @return 配置数组或默认数组
     */
    template <class T>
    std::vector<T> getArray(const std::string &path, const std::vector<T> defaultValue) const
    {
        return getArray<T>(path).value_or(defaultValue);
    }

    /**
     * @brief 获取 JSON 节点（可选返回）
     * @param path 节点路径
     * @return std::optional<json> 成功返回节点，失败返回 nullopt
     */
    inline std::optional<json> getNode(const std::string &) const;

    /**
     * @brief 获取根 JSON 对象
     * @return const json& 根节点引用
     */
    inline const json &getRoot() const;

    /**
     * @brief 重置配置状态
     *
     * 清空已加载的配置数据，重置加载状态和错误信息
     */
    inline void reset();

private:
    /**
     * @brief 私有构造函数（单例模式）
     */
    JsonConfig() = default;

    /**
     * @brief 根据路径获取 JSON 节点
     *
     * 支持点号分隔的嵌套路径，如 "database.host" 会依次访问 config["database"]["host"]
     *
     * @param path 节点路径（点号分隔）
     * @return json 指定路径的节点值
     * @throw std::runtime_error 路径中的键不存在时抛出异常
     */
    inline json getNodeByPath(const std::string &path) const;

    /**
     * @brief 通用取值模板
     * @tparam T 返回类型
     * @param path 配置项路径
     * @return std::optional<T> 成功返回值，失败返回 nullopt
     */
    template <class T>
    std::optional<T> getValue(const std::string &path) const
    {
        if (!loaded_)
            return std::nullopt;
        try
        {
            json node = getNodeByPath(path);
            return node.get<T>();
        }
        catch (const std::exception &e)
        {
            errorMsg_ = "获取配置项 [" + path + "] 失败：" + std::string(e.what());
            return std::nullopt;
        }
        catch (...)
        {
            errorMsg_ = "获取配置项 [" + path + "] 失败：未知错误";
            return std::nullopt;
        }
    }

    json config_;          ///< 存储解析后的 JSON 配置数据
    bool loaded_ = false;  ///< 配置是否已成功加载
    mutable std::string errorMsg_; ///< 最后一次错误信息
};

inline bool JsonConfig::load(const std::string &filePath)
{
    errorMsg_.clear();
    if (!std::filesystem::exists(filePath))
    {
        errorMsg_ = "配置文件不存在：" + filePath;
        return false;
    }
    try
    {
        std::ifstream ifs(filePath);
        if (!ifs.is_open())
        {
            errorMsg_ = "无法打开配置文件：" + filePath;
            return false;
        }
        config_ = json::parse(ifs);
        loaded_ = true;
        return true;
    }
    catch (const json::parse_error &e)
    {
        errorMsg_ = "JSON 解析失败：" + std::string(e.what());
        return false;
    }
    catch (const std::exception &e)
    {
        errorMsg_ = "加载配置失败：" + std::string(e.what());
        return false;
    }
}

inline bool JsonConfig::isLoaded() const
{
    return loaded_;
}

inline const std::string &JsonConfig::getErrorMsg() const
{
    return errorMsg_;
}

inline std::optional<bool> JsonConfig::getBool(const std::string &path) const
{
    return getValue<bool>(path);
}

inline std::optional<int> JsonConfig::getInt(const std::string &path) const
{
    return getValue<int>(path);
}

inline std::optional<uint64_t> JsonConfig::getUint64(const std::string &path) const
{
    return getValue<uint64_t>(path);
}

inline std::optional<double> JsonConfig::getDouble(const std::string &path) const
{
    return getValue<double>(path);
}

inline std::optional<std::string> JsonConfig::getString(const std::string &path) const
{
    return getValue<std::string>(path);
}

inline bool JsonConfig::getBool(const std::string &path, bool defaultValue) const
{
    return getBool(path).value_or(defaultValue);
}

inline int JsonConfig::getInt(const std::string &path, int defaultValue) const
{
    return getInt(path).value_or(defaultValue);
}

inline uint64_t JsonConfig::getUint64(const std::string &path, uint64_t defaultValue) const
{
    return getUint64(path).value_or(defaultValue);
}

inline double JsonConfig::getDouble(const std::string &path, double defaultValue) const
{
    return getDouble(path).value_or(defaultValue);
}

inline std::string JsonConfig::getString(const std::string &path, const std::string &defaultValue) const
{
    return getString(path).value_or(defaultValue);
}

inline std::optional<json> JsonConfig::getNode(const std::string &path) const
{
    if (!loaded_)
        return std::nullopt;
    try
    {
        return getNodeByPath(path);
    }
    catch (const std::exception &e)
    {
        errorMsg_ = "获取节点 [" + path + "] 失败：" + std::string(e.what());
        return std::nullopt;
    }
    catch (...)
    {
        errorMsg_ = "获取节点 [" + path + "] 失败：未知错误";
        return std::nullopt;
    }
}

inline const json &JsonConfig::getRoot() const
{
    return config_;
}

inline void JsonConfig::reset()
{
    config_.clear();
    loaded_ = false;
    errorMsg_.clear();
}

inline json JsonConfig::getNodeByPath(const std::string &path) const
{
    json node = config_;
    size_t start = 0;
    size_t end = path.find('.');

    // 遍历路径中的每个键（点号分隔）
    while (end != std::string::npos)
    {
        std::string key = path.substr(start, end - start);
        if (!node.contains(key))
        {
            throw std::runtime_error("键不存在：" + key);
        }
        node = node[key];
        start = end + 1;
        end = path.find('.', start);
    }

    // 获取最后一个键
    std::string lastKey = path.substr(start);
    if (!node.contains(lastKey))
    {
        throw std::runtime_error("键不存在：" + lastKey);
    }
    return node[lastKey];
}