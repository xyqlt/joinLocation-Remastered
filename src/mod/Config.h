#pragma once

// LeviLamina 0.13.5 的 ll/api/base/Concepts.h 使用了 MSVC 内部模板变量
// std::_Is_std_array_v / std::_Is_subrange_v，但没有自行包含 <array>/<ranges>。
// 在 MSVC 19.44 下，若 Concepts.h 先于这些标准头被包含会报 C3878 语法错误。
// 因此这里在包含任何 LeviLamina / MC 头文件之前先引入标准头。
#include <array>
#include <ranges>

#include <cstdint>
#include <mc/platform/UUID.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace join_location {

struct PlayerConfig {
    bool                     disabledNotice = false; // 是否禁用通知
    bool                     displayOthers  = true;  // 是否向他人显示通知
    bool                     isCached       = false; // 是否缓存
    std::string              ip             = "";    // IP
    std::string              realName       = "";    // 真实名称
    std::string              deviceName     = "";    // 设备名称
    std::vector<std::string> location       = {};    // 位置依次是[国家，省份，地级市，县镇，运营商]
    std::vector<std::string> weather        = {};    // 天气依次是[天气, 温度, 风向, 风力]
    std::int64_t             lastUpdate     = 0;     // 上次更新缓存的时间戳（秒）
};

struct Config {
    int         version               = 1;              // 配置文件版本
    bool        enabledPAPI           = true;           // 注册PAPI变量
    bool        enabledChat           = true;           // 显示在聊天栏
    bool        enabledToast          = true;           // 显示通知
    bool        enableCache           = true;           // 开启缓存
    bool        enableRegisterCommand = true;           // 开启注册命令
    bool        enableWeatherService  = true;           // 开启天气服务
    int         cacheTime             = 7;              // 缓存时间（天）
    std::string QweatherApiKey        = "";             // 和风天气 Api Key（仅在开启天气服务时生效）
    std::string command               = "joinlocation"; // 命令名
    std::string alias                 = "location";     // 命令别名
};

struct Data {
    int version = 1; // 数据文件版本
    // 使用 UUID 字符串作为 key，配合 ll::config 的反射序列化
    std::unordered_map<std::string, PlayerConfig> playerConfigs;
};

} // namespace join_location
