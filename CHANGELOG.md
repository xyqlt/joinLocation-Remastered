# 更新日志

本文件记录 joinLocation Remastered 的重要变更。格式参考
[Keep a Changelog](https://keepachangelog.com/zh-CN/1.1.0/)，版本号遵循语义化版本。

## [Unreleased]

### Changed

- IP 归属地查询由原来的第三方接口切换为小渡 API（`https://openapi.dwo.cc/api/ip`），同步更新字段解析和 README。

### Fixed

- 修复发布流程的变更日志提取与打包问题：移除 `extract-release-notes` 不支持的 `tag_name` 输入，补齐 CHANGELOG，并让打包阶段从默认分支读取随包文档。
- 修正 `lip.toml` 中发布资产 URL 的 tag 前缀，与仓库实际使用的 `2.0.0` 形式保持一致。

## [2.0.0] - 2026-12-20

### Added

- 支持查询并缓存玩家 IP 归属地、设备平台、所在地天气，可通过命令或 GUI 表单查看。
- 支持进服聊天栏提示和 Toast 提示，可配置缓存有效期、命令名与别名、天气服务等。

### Changed

- 适配 LeviLamina 26.60.14，迁移至 `lip.toml`（format 4）的包配置。

### Fixed

- CI 与发布构建安装 LLVM 22，修复 LeviLamina 依赖无法编译的问题。
