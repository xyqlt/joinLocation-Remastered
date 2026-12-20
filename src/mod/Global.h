#pragma once

#include "Config.h"
#include <mc/platform/UUID.h>

#include <array>
#include <functional>
#include <ll/api/data/Version.h>
#include <ll/api/io/Logger.h>
#include <ranges>
#include <string>
#include <vector>

#define VERSION ll::data::Version(2, 0, 0)

class Player;

// 模组日志器（由 Entry 管理的 ll::mod::Mod::getLogger() 提供）
ll::io::Logger&              logger();
extern join_location::Config config;
extern join_location::Data   Gdata;

// 监听器开关
void ListenerCall(bool enable);

// 初始化与服务器 tick 同步的任务池（需在服务器线程 / 模组启用时调用）
void initializeTaskPool();

// 在主线程（服务器线程）上执行任务
void runOnServerThread(std::function<void()> task);

// 玩家配置读取（不会插入不存在的条目）
join_location::PlayerConfig*        findPlayerConfig(mce::UUID const& uuid);
join_location::PlayerConfig&        playerConfigOf(mce::UUID const& uuid);
void                                setPlayerConfig(mce::UUID const& uuid, join_location::PlayerConfig const& playerConfig);
void                                setGlobalConfig(join_location::Config newConfig);

// 位置 / 天气查询
void getLocation(
    std::string                                                     ip,
    std::function<void(std::vector<std::string>, mce::UUID& uuid)> const& callback,
    mce::UUID const&                                                uuidA
);
void fetchWeather(
    std::string                                                        city,
    std::function<void(std::vector<std::string> weather)> const&       callback
);
void refreshPlayerInfo(mce::UUID const& uuid, bool feedback = false);
void refreshPlayerInfoWithLocation(
    mce::UUID const&                  uuid,
    std::vector<std::string>          location,
    std::string const&                ip
);
std::string urlEncode(std::string const& value);

// 工具函数
std::pair<std::string, std::string> SplitIpPort(std::string const& ipAndPort);
std::string                         getPlayerDeviceName(mce::UUID const& uuid);
std::string                         resolvesDomain(std::string const& domain);
bool                                isIP(std::string const& ip);

// 通知
bool displayNotice(mce::UUID const& uuid);
bool displayNoticeToPlayer(Player& receiver, join_location::PlayerConfig const& targetConfig);

// 展示辅助
std::string formatLocation(std::vector<std::string> const& location);
std::string formatWeather(std::vector<std::string> const& weather);
std::string formatPlayerInfo(mce::UUID const& uuid, join_location::PlayerConfig const& playerConfig);
std::vector<std::string> normalizeLocation(std::vector<std::string> location);

// 命令与表单
void registerCommands();
bool sendConfigForm(mce::UUID& uuid);
bool sendPlayerForm(mce::UUID& uuid);
