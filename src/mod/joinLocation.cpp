#include "Config.h"
#include "Global.h"

#include <ll/api/Config.h>
#include <ll/api/service/Bedrock.h>
#include <ll/api/thread/ServerThreadExecutor.h>
#include <mc/network/packet/ToastRequestPacket.h>
#include <mc/world/actor/player/Player.h>
#include <mc/world/level/Level.h>

#include <httplib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

std::int64_t nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string jsonString(nlohmann::json const& obj, char const* key) {
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_string()) return "";
    std::string value = it->get<std::string>();
    if (value == "*") return "";
    return value;
}

bool jsonCodeOk(nlohmann::json const& obj, char const* expectedString, long long expectedInt) {
    auto it = obj.find("code");
    if (it == obj.end()) return false;
    if (it->is_string()) return it->get<std::string>() == expectedString;
    if (it->is_number_integer()) return it->get<long long>() == expectedInt;
    return false;
}

// 异步 HTTP GET，回调在工作线程中被调用，回调内部需自行投递回服务器线程
void httpGet(std::string const& url, std::function<void(int, std::string)> callback) {
    std::thread([url, callback = std::move(callback)]() {
        try {
            auto schemeEnd = url.find("://");
            std::string scheme = (schemeEnd == std::string::npos) ? "http" : url.substr(0, schemeEnd);
            size_t hostStart = (schemeEnd == std::string::npos) ? 0 : schemeEnd + 3;
            auto pathStart = url.find('/', hostStart);
            std::string host = url.substr(
                hostStart,
                pathStart == std::string::npos ? std::string::npos : pathStart - hostStart
            );
            std::string path = (pathStart == std::string::npos) ? "/" : url.substr(pathStart);

            httplib::Client cli(scheme + "://" + host);
            cli.set_connection_timeout(5, 0);
            cli.set_read_timeout(10, 0);
            cli.enable_server_certificate_verification(false);

            httplib::Result res;
            for (int attempt = 0; attempt < 3; ++attempt) {
                res = cli.Get(path);
                bool transient = !res || res->status == 429 || (res->status >= 500 && res->status < 600);
                if (!transient) break;
                if (attempt < 2) std::this_thread::sleep_for(std::chrono::milliseconds(400 * (attempt + 1)));
            }
            if (!res) {
                logger().warn("HTTP GET 失败: {}", httplib::to_string(res.error()));
                if (callback) callback(-1, "");
                return;
            }
            if (callback) callback(res->status, res->body);
        } catch (std::exception const& e) {
            logger().error("HTTP 请求异常: {}", e.what());
            if (callback) callback(-1, "");
        } catch (...) {
            logger().error("HTTP 请求发生未知异常");
            if (callback) callback(-1, "");
        }
    }).detach();
}

std::string pickCity(std::vector<std::string> const& location) {
    if (location.size() > 2 && !location[2].empty()) return location[2];
    if (location.size() > 1 && !location[1].empty()) return location[1];
    if (!location.empty() && !location[0].empty()) return location[0];
    return "";
}

} // namespace

void initializeTaskPool() {
    // LeviLamina 26.x 移除了 TickSyncTaskPool，使用默认的服务器线程执行器。
    (void)ll::thread::ServerThreadExecutor::getDefault();
}

void runOnServerThread(std::function<void()> task) {
    if (!task) return;
    ll::thread::ServerThreadExecutor::getDefault().execute(std::move(task));
}

void getLocation(
    std::string                                                           ip,
    std::function<void(std::vector<std::string>, mce::UUID& uuid)> const& callback,
    mce::UUID const&                                                      uuidA
) {
    if (ip.empty()) {
        logger().warn("getLocation: IP 为空，跳过查询");
        runOnServerThread([callback, uuidA]() {
            auto uuidCopy = uuidA;
            if (callback) {
                try {
                    callback({}, uuidCopy);
                } catch (std::exception const& e) {
                    logger().error("回调异常: {}", e.what());
                }
            }
        });
        return;
    }

    std::string url = "https://openapi.dwo.cc/api/ip?ip=" + urlEncode(ip);
    httpGet(url, [callback, uuidA](int status, std::string body) {
        std::vector<std::string> result;
        try {
            if (status == 200) {
                auto dataJson = nlohmann::json::parse(body);
                bool validResponse = jsonCodeOk(dataJson, "200", 200) && dataJson.contains("data")
                                  && dataJson["data"].is_object() && dataJson["data"].contains("location")
                                  && dataJson["data"]["location"].is_object();
                if (validResponse) {
                    auto const& location = dataJson["data"]["location"];
                    result = {
                        jsonString(location, "country"),
                        jsonString(location, "province"),
                        jsonString(location, "city"),
                        jsonString(location, "district"),
                        jsonString(location, "isp"),
                    };
                } else {
                    logger().warn("位置查询失败: 接口返回错误或缺少 data.location, 响应: {}", body.substr(0, 200));
                }
            } else if (status >= 0) {
                logger().warn("位置查询失败: 接口返回 HTTP {}, 响应: {}", status, body.substr(0, 200));
            }
        } catch (std::exception const& e) {
            logger().error("解析位置数据失败: {}", e.what());
            result.clear();
        } catch (...) {
            result.clear();
        }

        runOnServerThread([callback, uuidA, result = std::move(result)]() {
            auto uuidCopy = uuidA;
            if (!callback) {
                logger().error("getLocation 回调为空! UUID: {}", uuidCopy.asString());
                return;
            }
            try {
                callback(result, uuidCopy);
            } catch (std::exception const& e) {
                logger().error("位置回调异常: {}", e.what());
            } catch (...) {
                logger().error("位置回调发生未知异常");
            }
        });
    });
}

void fetchWeather(std::string city, std::function<void(std::vector<std::string>)> const& callback) {
    auto finishEmpty = [callback]() {
        runOnServerThread([callback]() {
            if (callback) {
                try {
                    callback({});
                } catch (...) {
                }
            }
        });
    };

    if (!config.enableWeatherService || config.QweatherApiKey.empty() || city.empty()) {
        finishEmpty();
        return;
    }

    std::string key      = urlEncode(config.QweatherApiKey);
    std::string geoUrl   = "https://geoapi.qweather.com/v2/city/lookup?location=" + urlEncode(city) + "&key=" + key + "&number=1";

    httpGet(geoUrl, [key, callback, finishEmpty](int status, std::string body) {
        try {
            if (status != 200) {
                finishEmpty();
                return;
            }
            auto geo = nlohmann::json::parse(body);
            if (!jsonCodeOk(geo, "200", 200) || !geo.contains("location") || !geo["location"].is_array()
                || geo["location"].empty() || !geo["location"][0].is_object()) {
                finishEmpty();
                return;
            }
            std::string locationId = jsonString(geo["location"][0], "id");
            if (locationId.empty()) {
                finishEmpty();
                return;
            }

            std::string weatherUrl =
                "https://devapi.qweather.com/v7/weather/now?location=" + urlEncode(locationId) + "&key=" + key;

            httpGet(weatherUrl, [callback](int weatherStatus, std::string weatherBody) {
                std::vector<std::string> weather;
                try {
                    if (weatherStatus == 200) {
                        auto w = nlohmann::json::parse(weatherBody);
                        if (jsonCodeOk(w, "200", 200) && w.contains("now") && w["now"].is_object()) {
                            auto const& now = w["now"];
                            weather = {
                                jsonString(now, "text"),
                                jsonString(now, "temp").empty() ? "" : jsonString(now, "temp") + "°C",
                                jsonString(now, "windDir"),
                                jsonString(now, "windScale").empty() ? "" : jsonString(now, "windScale") + "级",
                            };
                        }
                    }
                } catch (std::exception const& e) {
                    logger().error("解析天气数据失败: {}", e.what());
                    weather.clear();
                } catch (...) {
                    weather.clear();
                }

                runOnServerThread([callback, weather = std::move(weather)]() {
                    if (!callback) return;
                    try {
                        callback(weather);
                    } catch (std::exception const& e) {
                        logger().error("天气回调异常: {}", e.what());
                    } catch (...) {
                        logger().error("天气回调发生未知异常");
                    }
                });
            });
        } catch (std::exception const& e) {
            logger().error("解析城市数据失败: {}", e.what());
            finishEmpty();
        } catch (...) {
            finishEmpty();
        }
    });
}

void refreshPlayerInfoWithLocation(
    mce::UUID const&         uuid,
    std::vector<std::string> location,
    std::string const&       ip
) {
    auto& playerConfig          = playerConfigOf(uuid);
    playerConfig.location       = normalizeLocation(std::move(location));
    playerConfig.ip             = ip;
    playerConfig.isCached       = true;
    playerConfig.lastUpdate     = nowSeconds();
    auto level                  = ll::service::getLevel();
    if (level) {
        if (auto* player = level->getPlayer(uuid)) {
            playerConfig.realName   = player->getRealName();
            playerConfig.deviceName = getPlayerDeviceName(uuid);
        }
    }
    if (config.enableCache) setPlayerConfig(uuid, playerConfig);
}

void refreshPlayerInfo(mce::UUID const& uuid, bool feedback) {
    auto level = ll::service::getLevel();
    if (!level) return;
    auto* player = level->getPlayer(uuid);
    if (!player) return;

    std::string ip   = SplitIpPort(player->getIPAndPort()).first;
    std::string name = player->getRealName();
    {
        auto& pc          = playerConfigOf(uuid);
        pc.ip             = ip;
        pc.realName       = name;
        pc.deviceName     = getPlayerDeviceName(uuid);
    }
    if (feedback) player->sendMessage("§e正在查询位置信息，请稍候...");

    getLocation(ip, [uuid, feedback](std::vector<std::string> result, mce::UUID&) {
        auto level = ll::service::getLevel();
        if (!level) return;
        auto* player = level->getPlayer(uuid);
        if (!player) return;
        if (result.empty()) {
            logger().warn("玩家{}的位置信息查询失败", player->getRealName());
            if (feedback) player->sendMessage("§c位置信息查询失败，请稍后重试");
            return;
        }

        auto& pc        = playerConfigOf(uuid);
        pc.location     = normalizeLocation(std::move(result));
        pc.ip           = SplitIpPort(player->getIPAndPort()).first;
        pc.realName     = player->getRealName();
        pc.deviceName   = getPlayerDeviceName(uuid);
        pc.isCached     = true;
        pc.lastUpdate   = nowSeconds();
        if (config.enableCache) setPlayerConfig(uuid, pc);
        logger().info("玩家{}位置信息已更新：{}", pc.realName, formatLocation(pc.location));

        auto finish = [uuid, feedback]() {
            auto level = ll::service::getLevel();
            if (!level) return;
            auto* player = level->getPlayer(uuid);
            if (!player) return;
            auto* pc = findPlayerConfig(uuid);
            if (!pc) return;
            if (feedback) {
                player->sendMessage("§a信息已刷新：\n" + formatPlayerInfo(uuid, *pc));
            } else {
                displayNotice(uuid);
            }
        };

        std::string city = pickCity(pc.location);
        bool weatherEnabled = config.enableWeatherService && !config.QweatherApiKey.empty() && !city.empty();
        if (weatherEnabled) {
            fetchWeather(city, [uuid, finish, feedback](std::vector<std::string> weather) {
                auto level = ll::service::getLevel();
                if (!level) return;
                if (!level->getPlayer(uuid)) return;
                auto& pc = playerConfigOf(uuid);
                if (!weather.empty()) {
                    pc.weather = std::move(weather);
                    if (config.enableCache) setPlayerConfig(uuid, pc);
                }
                (void)feedback;
                finish();
            });
        } else {
            finish();
        }
    }, uuid);
}

bool displayNotice(mce::UUID const& uuid) {
    auto level = ll::service::getLevel();
    if (!level) return false;
    auto* player = level->getPlayer(uuid);
    if (!player) return false;
    auto* playerConfig = findPlayerConfig(uuid);
    if (!playerConfig || !playerConfig->displayOthers) return false;

    join_location::PlayerConfig pc = *playerConfig;
    if (pc.realName.empty()) pc.realName = player->getRealName();
    if (pc.deviceName.empty()) pc.deviceName = getPlayerDeviceName(uuid);

    std::string location = formatLocation(pc.location);
    std::string weather  = formatWeather(pc.weather);
    std::string chatMessage = fmt::format(
        "§e欢迎来自 §b{}§e 的 §4{}§e 玩家 §a{}§e 加入服务器~",
        location,
        pc.deviceName,
        pc.realName
    );
    if (!pc.weather.empty()) chatMessage += fmt::format("\n§e当地天气：§f{}", weather);
    std::string toastTitle = fmt::format("§e{}加入了服务器~", pc.realName);

    level->forEachPlayer([&](Player& receiver) -> bool {
        auto* receiverConfig = findPlayerConfig(receiver.getUuid());
        if (receiverConfig && receiverConfig->disabledNotice) return true;
        if (config.enabledToast) {
            ToastRequestPacket pkt(toastTitle, chatMessage);
            receiver.sendNetworkPacket(pkt);
        }
        if (config.enabledChat) receiver.sendMessage(chatMessage);
        return true;
    });
    return true;
}

bool displayNoticeToPlayer(Player& receiver, join_location::PlayerConfig const& targetConfig) {
    std::string location = formatLocation(targetConfig.location);
    std::string message  = fmt::format(
        "§e玩家 §a{}§e 来自 §b{}§e，设备：§f{}",
        targetConfig.realName.empty() ? "未知" : targetConfig.realName,
        location,
        targetConfig.deviceName.empty() ? "未知设备" : targetConfig.deviceName
    );
    if (!targetConfig.weather.empty()) {
        message += fmt::format("\n§e当地天气：§f{}", formatWeather(targetConfig.weather));
    }
    if (config.enabledToast) {
        ToastRequestPacket pkt("§e玩家信息", message);
        receiver.sendNetworkPacket(pkt);
    }
    if (config.enabledChat) receiver.sendMessage(message);
    return true;
}

std::string formatLocation(std::vector<std::string> const& location) {
    std::string out;
    for (size_t i = 0; i < location.size() && i < 4; ++i) {
        if (location[i].empty()) continue;
        if (!out.empty()) out += " ";
        out += location[i];
    }
    if (out.empty()) out = "未知位置";
    if (location.size() > 4 && !location[4].empty()) {
        out += " (" + location[4] + ")";
    }
    return out;
}

std::string formatWeather(std::vector<std::string> const& weather) {
    std::string out;
    for (auto const& part : weather) {
        if (part.empty()) continue;
        if (!out.empty()) out += " ";
        out += part;
    }
    return out.empty() ? "未知" : out;
}

std::vector<std::string> normalizeLocation(std::vector<std::string> location) {
    location.resize(5);
    for (auto& part : location) {
        if (part == "\\0") part.clear();
    }
    return location;
}

std::string formatPlayerInfo(mce::UUID const& uuid, join_location::PlayerConfig const& playerConfig) {
    (void)uuid;
    return fmt::format(
        "§e玩家：§f{}\n§eIP：§f{}\n§e位置：§f{}\n§e天气：§f{}\n§e设备：§f{}",
        playerConfig.realName.empty() ? "未知" : playerConfig.realName,
        playerConfig.ip.empty() ? "未知" : playerConfig.ip,
        formatLocation(playerConfig.location),
        formatWeather(playerConfig.weather),
        playerConfig.deviceName.empty() ? "未知设备" : playerConfig.deviceName
    );
}
