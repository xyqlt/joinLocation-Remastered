#include "Config.h"
#include "Entry.h"
#include "Global.h"

#include <ll/api/Config.h>

join_location::PlayerConfig* findPlayerConfig(mce::UUID const& uuid) {
    auto it = Gdata.playerConfigs.find(uuid.asString());
    if (it == Gdata.playerConfigs.end()) return nullptr;
    return &it->second;
}

join_location::PlayerConfig& playerConfigOf(mce::UUID const& uuid) { return Gdata.playerConfigs[uuid.asString()]; }

void setPlayerConfig(mce::UUID const& uuid, join_location::PlayerConfig const& playerConfig) {
    Gdata.playerConfigs[uuid.asString()] = playerConfig;
    if (!ll::config::saveConfig(Gdata, join_location::Entry::getInstance().getSelf().getConfigDir() / "data.json")) {
        logger().warn("保存 data.json 失败");
    }
}

void setGlobalConfig(join_location::Config newConfig) {
    config = std::move(newConfig);
    if (!ll::config::saveConfig(config, join_location::Entry::getInstance().getSelf().getConfigDir() / "config.json")) {
        logger().warn("保存 config.json 失败");
    }
}
