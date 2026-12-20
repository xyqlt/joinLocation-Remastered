#include "Config.h"
#include "Global.h"

#include <ll/api/form/CustomForm.h>
#include <ll/api/service/Bedrock.h>
#include <mc/world/actor/player/Player.h>
#include <mc/world/level/Level.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace {

bool getBool(ll::form::CustomFormResult const& result, std::string const& key, bool fallback) {
    if (!result) return fallback;
    auto it = result->find(key);
    if (it == result->end()) return fallback;
    auto const& v = it->second;
    if (auto p = std::get_if<uint64>(&v)) return *p != 0;
    if (auto p = std::get_if<double>(&v)) return *p != 0.0;
    if (auto p = std::get_if<std::string>(&v)) return *p == "1" || *p == "true";
    return fallback;
}

double getNumber(ll::form::CustomFormResult const& result, std::string const& key, double fallback) {
    if (!result) return fallback;
    auto it = result->find(key);
    if (it == result->end()) return fallback;
    auto const& v = it->second;
    if (auto p = std::get_if<double>(&v)) return *p;
    if (auto p = std::get_if<uint64>(&v)) return static_cast<double>(*p);
    if (auto p = std::get_if<std::string>(&v)) {
        try {
            return std::stod(*p);
        } catch (...) {
            return fallback;
        }
    }
    return fallback;
}

std::string getString(ll::form::CustomFormResult const& result, std::string const& key, std::string fallback) {
    if (!result) return fallback;
    auto it = result->find(key);
    if (it == result->end()) return fallback;
    auto const& v = it->second;
    if (auto p = std::get_if<std::string>(&v)) return *p;
    if (auto p = std::get_if<uint64>(&v)) return std::to_string(*p);
    if (auto p = std::get_if<double>(&v)) {
        if (std::floor(*p) == *p) return std::to_string(static_cast<long long>(*p));
        return std::to_string(*p);
    }
    return fallback;
}

std::string trim(std::string s) {
    auto isSpace = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    size_t begin = 0;
    while (begin < s.size() && isSpace(static_cast<unsigned char>(s[begin]))) ++begin;
    size_t end = s.size();
    while (end > begin && isSpace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(begin, end - begin);
}

} // namespace

bool sendPlayerForm(mce::UUID& uuid) {
    auto level = ll::service::getLevel();
    if (!level) return false;
    auto* player = level->getPlayer(uuid);
    if (!player) return false;

    auto form = ll::form::CustomForm();

    if (player->isOperator()) {
        auto playerNames = std::make_shared<std::vector<std::string>>();
        level->forEachPlayer([&](Player& p) -> bool {
            playerNames->push_back(p.getRealName());
            return true;
        });

        form.setTitle("§e查询信息");
        form.appendLabel("当前版本：" + std::string(VERSION.to_string()));
        form.appendLabel("当前配置版本：" + std::to_string(config.version));
        form.appendLabel(fmt::format("当前配置是否启用缓存：{}", config.enableCache ? "是" : "否"));
        form.appendDropdown("playerDropDown", "选择玩家", *playerNames);
        form.appendInput("url", "输入IP地址或域名（开启下方开关后生效）");
        form.appendToggle("enableCache", "是否以缓存查询", false);
        form.appendToggle("enableQueryUrl", "是否以url查询", false);

        form.sendTo(
            *player,
            [playerNames](Player& player, ll::form::CustomFormResult const& result, ll::form::FormCancelReason) {
                if (!result || !result.has_value()) {
                    player.sendMessage("§c表单已放弃");
                    return;
                }

                std::string targetName;
                auto        dropIt = result->find("playerDropDown");
                if (dropIt != result->end()) {
                    auto const& v = dropIt->second;
                    if (auto str = std::get_if<std::string>(&v)) {
                        targetName = *str;
                    } else if (auto idx = std::get_if<uint64>(&v)) {
                        if (*idx < playerNames->size()) targetName = (*playerNames)[*idx];
                    } else if (auto idxD = std::get_if<double>(&v)) {
                        size_t i = static_cast<size_t>(*idxD);
                        if (i < playerNames->size()) targetName = (*playerNames)[i];
                    }
                }

                bool        useCache = getBool(result, "enableCache", false);
                bool        useUrl   = getBool(result, "enableQueryUrl", false);
                std::string url      = trim(getString(result, "url", ""));

                auto lvl = ll::service::getLevel();
                if (!lvl) return;

                std::string queryIp;
                if (useUrl) {
                    if (url.empty()) {
                        player.sendMessage("§c请输入IP地址或域名");
                        return;
                    }
                    if (isIP(url)) {
                        queryIp = url;
                    } else {
                        queryIp = resolvesDomain(url);
                        if (queryIp.empty()) {
                            player.sendMessage("§c域名解析失败：" + url);
                            return;
                        }
                    }
                } else {
                    if (targetName.empty()) {
                        player.sendMessage("§c未选择玩家");
                        return;
                    }
                    auto* target = lvl->getPlayer(targetName);
                    if (!target) {
                        player.sendMessage("§c未找到玩家：" + targetName);
                        return;
                    }
                    queryIp = SplitIpPort(target->getIPAndPort()).first;
                    if (queryIp.empty()) {
                        player.sendMessage("§c无法获取该玩家的IP地址");
                        return;
                    }
                    if (useCache) {
                        auto* pc = findPlayerConfig(target->getUuid());
                        if (pc && pc->isCached && !pc->location.empty() && pc->ip == queryIp) {
                            player.sendMessage("§a" + formatPlayerInfo(target->getUuid(), *pc));
                            return;
                        }
                        player.sendMessage("§e该玩家暂无有效缓存，正在实时查询...");
                    }
                }

                player.sendMessage("§e正在查询 " + queryIp + " ...");
                mce::UUID uuidCopy = player.getUuid();
                getLocation(queryIp, [uuidCopy, queryIp](std::vector<std::string> location, mce::UUID&) {
                    auto lvl = ll::service::getLevel();
                    if (!lvl) return;
                    auto* p = lvl->getPlayer(uuidCopy);
                    if (!p) return;
                    if (location.empty()) {
                        p->sendMessage("§c查询失败：" + queryIp);
                        return;
                    }
                    location = normalizeLocation(std::move(location));
                    p->sendMessage("§aIP：§f" + queryIp + "\n§e位置：§f" + formatLocation(location));

                    std::string city;
                    if (location.size() > 2 && !location[2].empty()) city = location[2];
                    else if (location.size() > 1 && !location[1].empty()) city = location[1];
                    else if (!location.empty()) city = location[0];

                    if (!city.empty() && config.enableWeatherService && !config.QweatherApiKey.empty()) {
                        fetchWeather(city, [uuidCopy](std::vector<std::string> weather) {
                            auto lvl = ll::service::getLevel();
                            if (!lvl) return;
                            auto* p = lvl->getPlayer(uuidCopy);
                            if (!p) return;
                            if (!weather.empty()) p->sendMessage("§e天气：§f" + formatWeather(weather));
                        });
                    }
                }, uuidCopy);
            }
        );
    } else {
        join_location::PlayerConfig display;
        if (auto* pc = findPlayerConfig(uuid)) display = *pc;
        if (display.realName.empty()) display.realName = player->getRealName();
        if (display.ip.empty()) display.ip = SplitIpPort(player->getIPAndPort()).first;
        if (display.deviceName.empty()) display.deviceName = getPlayerDeviceName(uuid);

        form.setTitle("§e我的信息");
        form.appendLabel("§e玩家：§f" + display.realName);
        form.appendLabel("§eIP：§f" + (display.ip.empty() ? "未知" : display.ip));
        form.appendLabel("§e位置：§f" + formatLocation(display.location));
        form.appendLabel("§e天气：§f" + formatWeather(display.weather));
        form.appendLabel("§e设备：§f" + (display.deviceName.empty() ? "未知设备" : display.deviceName));
        form.appendToggle("refresh", "刷新我的信息", false);

        form.sendTo(
            *player,
            [](Player& player, ll::form::CustomFormResult const& result, ll::form::FormCancelReason) {
                if (!result || !result.has_value()) {
                    player.sendMessage("§c表单已放弃");
                    return;
                }
                if (getBool(result, "refresh", false)) {
                    player.sendMessage("§e正在刷新信息，请稍候...");
                    mce::UUID u = player.getUuid();
                    refreshPlayerInfo(u, true);
                }
            }
        );
    }
    return true;
}

bool sendConfigForm(mce::UUID& uuid) {
    auto level = ll::service::getLevel();
    if (!level) return false;
    auto* player = level->getPlayer(uuid);
    if (!player) return false;
    if (!player->isOperator()) {
        player->sendMessage("§c你没有权限使用此命令");
        return false;
    }

    auto form = ll::form::CustomForm();
    form.setTitle("§e设置");
    form.appendLabel("§e当前配置文件版本: " + std::to_string(config.version));
    form.appendToggle("enabledPAPI", "是否启用PAPI变量注册", config.enabledPAPI);
    form.appendToggle("enabledChat", "是否启用全局聊天栏显示", config.enabledChat);
    form.appendToggle("enabledToast", "是否启用全局通知", config.enabledToast);
    form.appendToggle("enableCache", "是否启用缓存", config.enableCache);
    form.appendToggle("enableRegisterCommand", "是否启用注册命令", config.enableRegisterCommand);
    form.appendToggle("enableWeatherService", "是否启用天气服务", config.enableWeatherService);
    form.appendSlider("cacheTime", "缓存时间(天)", 1.00, 30.00, 1.0, config.cacheTime);
    form.appendInput("QweatherApiKey", "和风天气ApiKey（仅在开启天气服务时生效）", "ApiKey", config.QweatherApiKey);
    form.appendInput("command", "自定义命令", "自定义命令", config.command);
    form.appendInput("alias", "自定义别名", "自定义别名", config.alias);

    form.sendTo(
        *player,
        [](Player& player, ll::form::CustomFormResult const& result, ll::form::FormCancelReason) {
            if (!result || !result.has_value()) {
                player.sendMessage("§c表单已放弃");
                return;
            }
            join_location::Config newConfig = config;
            newConfig.enabledPAPI           = getBool(result, "enabledPAPI", config.enabledPAPI);
            newConfig.enabledChat           = getBool(result, "enabledChat", config.enabledChat);
            newConfig.enabledToast          = getBool(result, "enabledToast", config.enabledToast);
            newConfig.enableCache           = getBool(result, "enableCache", config.enableCache);
            newConfig.enableRegisterCommand = getBool(result, "enableRegisterCommand", config.enableRegisterCommand);
            newConfig.enableWeatherService  = getBool(result, "enableWeatherService", config.enableWeatherService);
            int cacheTime = static_cast<int>(std::llround(getNumber(result, "cacheTime", config.cacheTime)));
            newConfig.cacheTime       = std::clamp(cacheTime, 1, 30);
            newConfig.QweatherApiKey  = trim(getString(result, "QweatherApiKey", config.QweatherApiKey));
            std::string command       = trim(getString(result, "command", config.command));
            if (command.empty()) {
                player.sendMessage("§e命令名不能为空，已保留原命令名");
                command = config.command;
            }
            newConfig.command = command;
            newConfig.alias   = trim(getString(result, "alias", config.alias));

            bool commandChanged = newConfig.command != config.command || newConfig.alias != config.alias
                               || newConfig.enableRegisterCommand != config.enableRegisterCommand;
            setGlobalConfig(newConfig);
            player.sendMessage("§a配置已保存");
            if (commandChanged) player.sendMessage("§e命令名/别名/命令注册项已修改，重启服务器后生效");
            if (newConfig.enableWeatherService && newConfig.QweatherApiKey.empty()) {
                player.sendMessage("§e提示：未填写和风天气ApiKey，天气服务不会生效");
            }
        }
    );
    return true;
}
