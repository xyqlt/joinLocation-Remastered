#include "Config.h"
#include "Global.h"

#include <ll/api/event/EventBus.h>
#include <ll/api/event/ListenerBase.h>
#include <ll/api/event/player/PlayerJoinEvent.h>
#include <ll/api/service/Bedrock.h>
#include <mc/world/actor/player/Player.h>
#include <mc/world/level/Level.h>

#include <chrono>

ll::event::ListenerPtr joinEventListener;

void ListenerCall(bool enable) {
    auto& eventBus = ll::event::EventBus::getInstance();
    if (enable) {
        if (joinEventListener) return;
        joinEventListener = eventBus.emplaceListener<ll::event::PlayerJoinEvent>([](ll::event::PlayerJoinEvent& event) {
            Player& player = event.self();
            if (player.isSimulatedPlayer()) return;

            mce::UUID uuid       = player.getUuid();
            std::string name     = player.getRealName();
            std::string ip       = SplitIpPort(player.getIPAndPort()).first;
            std::string device   = getPlayerDeviceName(uuid);

            if (!config.enableCache) {
                logger().info("玩家{}信息缓存已关闭，正在实时查询...", name);
                refreshPlayerInfo(uuid, false);
                return;
            }

            auto* pc = findPlayerConfig(uuid);
            bool  valid = false;
            if (pc && pc->isCached && !pc->location.empty() && pc->ip == ip && pc->deviceName == device
                && pc->realName == name && pc->lastUpdate > 0) {
                auto now = std::chrono::duration_cast<std::chrono::seconds>(
                               std::chrono::system_clock::now().time_since_epoch()
                )
                               .count();
                std::int64_t maxAge = static_cast<std::int64_t>(config.cacheTime) * 24 * 60 * 60;
                valid               = (now - pc->lastUpdate) <= maxAge;
            }

            if (!valid) {
                logger().warn("玩家{}信息没有缓存或已过期,正在更新...", name);
                refreshPlayerInfo(uuid, false);
            } else {
                displayNotice(uuid);
            }
        });
    } else if (joinEventListener) {
        eventBus.removeListener(joinEventListener);
        joinEventListener.reset();
    }
}
