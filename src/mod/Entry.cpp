#include "Config.h"
#include "Entry.h"
#include "Global.h"

#include <ll/api/Config.h>
#include <ll/api/event/EventBus.h>
#include <ll/api/event/command/ServerCommandRegisterEvent.h>
#include <ll/api/mod/RegisterHelper.h>
#include <nlohmann/json.hpp>

#include <memory>

join_location::Config config;
join_location::Data   Gdata;

namespace join_location {

namespace {
ll::event::ListenerPtr commandRegisterListener;
bool                   commandsRegistered = false;

void ensureCommandRegisterListener() {
    if (commandRegisterListener) return;
    commandRegisterListener =
        ll::event::EventBus::getInstance().emplaceListener<ll::event::ServerCommandRegisterEvent>(
            [](ll::event::ServerCommandRegisterEvent&) {
                commandsRegistered = config.enableRegisterCommand && registerCommands();
            }
        );
    if (!commandRegisterListener) {
        logger().warn("命令注册事件监听失败");
    }
}
}

Entry& Entry::getInstance() {
    static Entry instance;
    return instance;
}

namespace {

bool dataUpdater(Data&, nlohmann::ordered_json& data) {
    if (!data.contains("playerConfigs") || !data["playerConfigs"].is_object()) {
        data["playerConfigs"] = nlohmann::ordered_json::object();
        return true;
    }
    for (auto& [key, value] : data["playerConfigs"].items()) {
        if (!value.is_object()) {
            value = nlohmann::ordered_json::object();
        }
        if (!value.contains("disabledNotice")) value["disabledNotice"] = false;
        if (!value.contains("displayOthers")) value["displayOthers"] = true;
        if (!value.contains("isCached")) value["isCached"] = false;
        if (!value.contains("ip")) value["ip"] = "";
        if (!value.contains("realName")) value["realName"] = "";
        if (!value.contains("deviceName")) value["deviceName"] = "";
        if (!value.contains("location")) value["location"] = nlohmann::ordered_json::array();
        if (!value.contains("weather")) value["weather"] = nlohmann::ordered_json::array();
        if (!value.contains("lastUpdate")) value["lastUpdate"] = static_cast<std::int64_t>(0);
        if (value["location"].is_array()) {
            for (auto& part : value["location"]) {
                if (part.is_string() && part.get<std::string>() == "\\0") part = "";
            }
        }
    }
    return true;
}

} // namespace

bool Entry::load() {
    getSelf().getLogger().debug("Loading config...");
    auto configPath = getSelf().getConfigDir() / "config.json";
    auto dataPath   = getSelf().getConfigDir() / "data.json";

    try {
        ll::config::loadConfig(config, configPath);
        ll::config::loadConfig(Gdata, dataPath, dataUpdater);
        ll::config::saveConfig(config, configPath);
        ll::config::saveConfig(Gdata, dataPath);
    } catch (std::exception const& e) {
        getSelf().getLogger().error("Failed to load config: {}", e.what());
        return false;
    }
    getSelf().getLogger().info(
        fmt::format(fmt::fg(fmt::color::pink), "模组JoinLocation重制版已加载！版本：{}", VERSION.to_string())
    );
    // LeviLamina 26.60 在服务器启动后才启用模组，而命令注册事件在此之前触发。
    // 因此必须在 load 阶段就监听事件，不能等到 enable 阶段。
    ensureCommandRegisterListener();
    return true;
}

bool Entry::enable() {
    getSelf().getLogger().debug("Enabling...");
    initializeTaskPool();
    ListenerCall(true);
    ensureCommandRegisterListener();
    if (config.enableRegisterCommand && !commandsRegistered) {
        // 热启用模组时命令注册事件已经结束，直接补注册本次缺失的命令。
        commandsRegistered = registerCommands();
    }
    return true;
}

bool Entry::disable() {
    getSelf().getLogger().debug("Disabling...");
    if (commandRegisterListener) {
        ll::event::EventBus::getInstance().removeListener(commandRegisterListener);
        commandRegisterListener.reset();
    }
    commandsRegistered = false;
    ListenerCall(false);
    return true;
}

} // namespace join_location

ll::io::Logger& logger() { return join_location::Entry::getInstance().getSelf().getLogger(); }

LL_REGISTER_MOD(join_location::Entry, join_location::Entry::getInstance());
