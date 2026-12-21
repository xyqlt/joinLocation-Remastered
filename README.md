# joinLocation Remastered

一个用于 **LeviLamina** 的玩家信息查询插件（适配 LeviLamina `26.60.14`）。

玩家进服时自动查询并缓存其 IP 归属地、设备信息与天气，并可通过命令或 GUI 表单查看自己或其他玩家的信息。

## 功能

- 玩家加入时自动查询 IP 归属地（小渡 API：`https://openapi.dwo.cc/api/ip`）并缓存到 `data.json`
- 自动解析玩家设备平台并显示中文设备名
- 可选接入和风天气（QWeather）查询所在地实时天气与天气预报
- 进服提示：支持聊天栏提示、Toast 提示
- 缓存与过期控制（`enableCache`、`cacheTime`）
- 命令开关与命令名/别名自定义
- 配置文件表单（OP 可用）与玩家信息查询表单

## 命令

| 命令 | 权限 | 说明 |
| --- | --- | --- |
| `/joinlocation config gui` | OP | 打开插件配置表单 |
| `/joinlocation query gui` | 所有玩家 | 选择玩家并查看其 IP / 归属地 / 设备 / 天气信息 |
| `/joinlocation query <玩家>` | 所有玩家 | 直接查询指定玩家信息 |

命令名与别名可在配置中修改（默认 `joinlocation` / `location`）。

## 配置

首次启动后在 `config/joinLocation/config.json` 生成，主要字段：

- `enabledPAPI`：预留的 PlaceholderAPI 开关
- `enabledChat` / `enabledToast`：进服时聊天提示 / Toast 提示
- `enableCache` / `cacheTime`：是否缓存及缓存有效天数（默认 7 天）
- `enableRegisterCommand`：是否注册命令（默认开启）
- `enableWeatherService` / `QweatherApiKey`：天气服务及和风天气 API Key
- `command` / `alias`：命令名与别名

## 构建

需要：

- [xmake](https://xmake.io) **3.0+**
- **clang-cl**（LLVM，加入 `PATH`）
- Visual Studio 2022（提供 Windows SDK 与运行时）

```bash
xmake f -y -p windows -a x64 -m release
xmake
```

构建产物位于 `bin/joinLocation/`（`joinLocation.dll`、`manifest.json`、`joinLocation.pdb`）。

若依赖下载失败，可先执行 `xmake repo -u` 更新仓库，必要时设置 `CURL_CA_BUNDLE` 指向本地 CA 证书文件。

## 许可

见 [LICENSE](LICENSE)。
