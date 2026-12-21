#include "Config.h"
#include "Global.h"

#include <ll/api/service/Bedrock.h>
#include <magic_enum.hpp>
#include <mc/world/actor/player/Player.h>
#include <mc/world/level/Level.h>

#include <winsock2.h>
#include <ws2tcpip.h>

#include <string>
#include <unordered_map>

#pragma comment(lib, "Ws2_32.lib")

std::string getPlayerDeviceName(mce::UUID const& uuid) {
    auto level = ll::service::getLevel();
    if (!level) return "";
    auto* player = level->getPlayer(uuid);
    if (!player) return "";
    // LeviLamina 26.x (BDS 26.60) 移除了 Player::getPlatform()，平台保存在公开成员 mBuildPlatform 中。
    auto deviceName = std::string(magic_enum::enum_name(player->mBuildPlatform));
    static std::unordered_map<std::string, std::string> const device{
        {"Google",                 "安卓设备"       },
        {"IOS",                    "苹果设备"       },
        {"Osx",                    "macOS设备"      },
        {"Amazon",                 "亚马逊设备"     },
        {"GearVRDeprecated",       "三星GearVR"    },
        {"UwpDeprecated",          "Windows"        },
        {"Win32",                  "Windows"        },
        {"Dedicated",              "专用服务器"     },
        {"TvOSDeprecated",         "苹果tvOS"      },
        {"Sony",                   "PlayStation主机"},
        {"Nintendo",               "任天堂Switch"   },
        {"Xbox",                   "Xbox主机"       },
        {"WindowsPhoneDeprecated", "Windows Phone"  },
        {"Linux",                  "Linux"          },
        {"Unknown",                "未知设备"       }
    };
    auto it = device.find(deviceName);
    if (it == device.end()) return "未知设备";
    return it->second;
}

std::pair<std::string, std::string> SplitIpPort(std::string const& ipAndPort) {
    if (ipAndPort.empty()) return {};

    // [IPv6]:port
    if (ipAndPort.front() == '[') {
        auto end = ipAndPort.find(']');
        if (end != std::string::npos) {
            std::string port;
            if (end + 1 < ipAndPort.size() && ipAndPort[end + 1] == ':') port = ipAndPort.substr(end + 2);
            return {ipAndPort.substr(1, end - 1), port};
        }
    }

    auto first = ipAndPort.find(':');
    if (first == std::string::npos) return {ipAndPort, ""};

    auto last = ipAndPort.rfind(':');
    if (first == last) return {ipAndPort.substr(0, first), ipAndPort.substr(first + 1)};

    // 兼容未带方括号的 IPv6:port；getIPAndPort 末尾端口为 1~5 位数字
    auto        host = ipAndPort.substr(0, last);
    std::string port = ipAndPort.substr(last + 1);
    if (!port.empty() && port.size() <= 5 && isIP(host)) {
        bool numericPort = true;
        for (unsigned char c : port) {
            if (c < '0' || c > '9') {
                numericPort = false;
                break;
            }
        }
        if (numericPort) return {host, port};
    }

    // 没有端口的合法 IPv6
    return {ipAndPort, ""};
}

bool isIP(std::string const& ip) {
    if (ip.empty()) return false;
    in_addr  addr4{};
    in6_addr addr6{};
    if (inet_pton(AF_INET, ip.c_str(), &addr4) == 1) return true;
    if (inet_pton(AF_INET6, ip.c_str(), &addr6) == 1) return true;
    return false;
}

std::string resolvesDomain(std::string const& domain) {
    if (domain.empty()) return "";
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        logger().error("WSAStartup failed");
        return "";
    }
    addrinfo hints{};
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res     = nullptr;
    std::string result;
    if (getaddrinfo(domain.c_str(), nullptr, &hints, &res) == 0 && res != nullptr) {
        char buf[INET_ADDRSTRLEN] = {};
        auto* addr                = reinterpret_cast<sockaddr_in*>(res->ai_addr);
        if (inet_ntop(AF_INET, &addr->sin_addr, buf, sizeof(buf)) != nullptr) {
            result = buf;
        }
    }
    if (res) freeaddrinfo(res);
    WSACleanup();
    return result;
}

std::string urlEncode(std::string const& value) {
    static char const* hex = "0123456789ABCDEF";
    std::string        out;
    out.reserve(value.size() * 3);
    for (unsigned char c : value) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'
            || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0x0F]);
        }
    }
    return out;
}
