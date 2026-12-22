# bandori-hmos

在 HarmonyOS NEXT 上运行 Android / Unity IL2CPP 应用的实验性兼容层。工程由 ArkTS 宿主、C/C++ 运行时和本地构建工具组成。目标架构为 arm64-v8a。

仓库不分发游戏 APK、游戏动态库、账号数据或签名材料。本地构建需要自行准备 APK 和开发环境。

## 从哪里开始

| 任务 | 入口 |
| --- | --- |
| 打开 HarmonyOS 工程 | 用 DevEco Studio 打开 [app/](app/) |
| 准备 APK 与编译原生运行时 | [构建说明](docs/BUILD.md) |
| 查看版本更新 | [变更记录](docs/CHANGELOG.md) |
| 了解启动流程、查找模块或添加源码 | [架构与维护约定](docs/ARCHITECTURE.md) |
| 了解目标平台与适配范围 | [兼容性](docs/COMPATIBILITY.md) |
| 查看许可证与第三方来源 | [许可与来源](docs/LEGAL.md) |

## 目录

| 目录 | 维护内容 |
| --- | --- |
| [app/](app/) | HarmonyOS 工程，包含 ArkTS 页面、生命周期和 N-API 宿主 |
| [runtime/](runtime/) | 按职责划分的虚拟机、Java / Android API、原生适配和 Unity 运行时 |
| [tools/](tools/) | APK 准备、源码组装、原生编译与产物检查 |
| [third_party/](third_party/) | 构建依赖的上游源码、许可证和来源记录 |
| [docs/](docs/) | 架构、构建环境、兼容范围与许可说明 |

原生运行时的构建入口为 [tools/build_native.ps1](tools/build_native.ps1)，源码目录与编译单元清单见 [tools/runtime_sources.py](tools/runtime_sources.py)。生成文件和编译中间产物放在本地 `build/`，宿主的编译产物由 Hvigor 管理。

## 许可证

项目原创部分采用 [AGPL-3.0](LICENSE)。继承自 Project Lunaria 的文件保留 [MPL-2.0](runtime/vm/dvm/LICENSE)。第三方依赖遵循各自的许可证。
