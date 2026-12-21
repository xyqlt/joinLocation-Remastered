#include "Config.h"
#include "Global.h"

#include <ll/api/command/CommandHandle.h>
#include <ll/api/command/CommandRegistrar.h>
#include <ll/api/service/Bedrock.h>
#include <mc/server/commands/CommandOrigin.h>
#include <mc/server/commands/CommandOutput.h>
#include <mc/server/commands/CommandPermissionLevel.h>
#include <mc/world/actor/player/Player.h>
#include <mc/world/level/Level.h>

bool registerCommands() {
    auto commandRegistry = ll::service::getCommandRegistry();
    if (!commandRegistry) {
        logger().error("failed to get command registry");
        return false;
    }

    auto& command = ll::command::CommandRegistrar::getInstance(false)
                        .getOrCreateCommand(config.command, "查询ip地址", CommandPermissionLevel::Any);
    if (!config.alias.empty()) command.alias(config.alias);

    command.overload<>().text("config").text("gui").execute(
        [](CommandOrigin const& ori, CommandOutput& output) {
            auto* entity = ori.getEntity();
            if (entity == nullptr || !entity->isPlayer()) {
                output.error("控制台不支持此命令");
                return;
            }
            auto* player = static_cast<Player*>(entity);
            if (!player->isOperator()) {
                output.error("你没有权限使用此命令");
                return;
            }
            mce::UUID uuid = player->getUuid();
            sendConfigForm(uuid);
        }
    );

    command.overload<>().text("query").text("gui").execute(
        [](CommandOrigin const& ori, CommandOutput& output) {
            auto* entity = ori.getEntity();
            if (entity == nullptr || !entity->isPlayer()) {
                output.error("控制台不支持此命令");
                return;
            }
            auto* player = static_cast<Player*>(entity);
            mce::UUID uuid = player->getUuid();
            sendPlayerForm(uuid);
        }
    );
    return true;
}
