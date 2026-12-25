# 架构与维护约定

## 宿主与运行时如何配合

HarmonyOS 工程位于 [app/](../app/)。宿主负责系统资源和页面生命周期，运行时负责执行 DEX、提供 Android 接口、加载原生库和驱动 Unity。两者分别构建，在应用进程内通过动态库接口协作。

1. [EntryAbility.ets](../app/entry/src/main/ets/entryability/EntryAbility.ets) 读取运行配置，准备本地 APK，调用 `appVmCreate`，并转发前后台与销毁事件。
2. [Index.ets](../app/entry/src/main/ets/pages/Index.ets) 管理页面和 XComponent。窗口可用后调用 `appVmWindowReady`。
3. [probe.cpp](../app/entry/src/main/cpp/probe.cpp) 承接 N-API 调用，加载 `libsdktrace.so`，注册宿主回调。应用 VM 路径查找 `sdk_app_vm_run`。
4. [运行时入口模板](../runtime/vm/bootstrap/strict_runtime.c) 与 [入口变换](../tools/app_vm_transform.py) 共同定义应用 VM 的启动代码。具体入口取决于构建时选择的模式。
5. [Unity 驱动](../runtime/unity/player/unity_player_probe.c) 与 [JNI 桥](../runtime/native/jni/jni_bridge.c) 连接引擎、对象模型和系统服务。

[CMakeLists.txt](../app/entry/src/main/cpp/CMakeLists.txt) 定义宿主的 `probe` 和 `probe_payload` 两个目标。共享头文件以 `runtime/` 为包含根目录。宿主通过 [类型声明](../app/entry/src/main/cpp/types/libprobe/Index.d.ts) 向 ArkTS 暴露原生接口。

## 输入、帧回调与回收

- 宿主在发布触摸接口前调用 `sdk_input_configure`。应用默认使用[多指输入](../runtime/unity/input/multitouch_runtime.inc)，显式设置 `multitouch-enable=0` 可使用单指兼容路径。只有队列为空且所有触点都已释放时才切换模式。队列为每个已接收的触点预留收尾空间。
- `EntryAbility` 通过窗口事件更新可见性和焦点快照。运行时优先读取快照，快照不可用时才向 ArkTS 查询。应用前后台生命周期仍由 `onForeground` 和 `onBackground` 驱动。
- [Choreographer](../runtime/android/view/choreographer_runtime.inc) 的帧请求内含队列节点。原生 VSync 回调只负责排队，[Looper](../runtime/java/concurrent/thread_runtime.c) 在单次派发结束后释放借用。取消方只清理已从队列摘除的任务，已出队的任务由派发方清理。
- 常驻 VM 仅在[后台回收窗口](../runtime/vm/gc/gc_background.inc)尝试 GC。JNI 非法释放负例仅在独立探针中运行。无法可靠枚举引用时保留全部对象，保留手动回收请求和原内存压力基线。

## 按职责定位源码

| 范围 | 子目录 | 从这里开始 |
| --- | --- | --- |
| [虚拟机](../runtime/vm/) | `bootstrap`、`dvm`、`include`、`gc`、`memory`、`thread` | [指令执行](../runtime/vm/dvm/dvm.c)、[DEX 解析](../runtime/vm/dvm/dex.c)、[对象目录](../runtime/vm/gc/gc_directory.inc) |
| [Java 运行库](../runtime/java/) | `lang`、`collections`、`concurrent`、`io`、`util`、`security` | [反射](../runtime/java/lang/reflection_runtime.c)、[线程](../runtime/java/concurrent/thread_runtime.c) |
| [Android 框架](../runtime/android/) | `app`、`content`、`package`、`system`、`view` | [Activity](../runtime/android/app/activity_runtime.c)、[偏好设置](../runtime/android/content/prefs_runtime.c)、[显示参数](../runtime/android/view/display_runtime.c) |
| [原生适配](../runtime/native/) | `elf`、`jni`、`compat`、`window`、`media`、`audio`、`bridges` | [ELF 加载](../runtime/native/elf/elf_loader.c)、[窗口](../runtime/native/window/egl_window_runtime.c)、[音频桥](../runtime/native/audio/aaudio_bridge.cpp) |
| [Unity](../runtime/unity/) | `player`、`input` | [播放器](../runtime/unity/player/unity_player_probe.c)、[触摸事件](../runtime/unity/input/touch_worker.inc) |
| [网络](../runtime/network/) | `socket`、`http`、`tls` | [网络状态](../runtime/network/socket/network_runtime.c)、[TLS 客户端](../runtime/network/tls/tls_client.c) |
| [存储与资源](../runtime/storage/) | `assets`、`sqlite` | [资源读取](../runtime/storage/assets/asset_reader.c)、[数据库接口](../runtime/storage/sqlite/sqlite_runtime.c) |
| [运行时诊断](../runtime/diagnostics/) | 日志、计时和等待状态 | [日志实现](../runtime/diagnostics/diagnostic_log.c)、[帧计时](../runtime/diagnostics/perf_attr.c) |

## 源码如何进入构建

[源码清单](../tools/runtime_sources.py) 集中描述模块目录、临时路径和编译单元。[构建脚本](../tools/build_runtime.py) 从这些目录复制源文件，在本地副本上完成入口变换、头文件生成、编译和链接。

| 维护位置 | 组装后的相对路径 |
| --- | --- |
| `runtime/vm/dvm/` | `generated/dvm/` |
| `runtime/vm/include/` | `generated/` |
| `MODULES` 中的其他目录 | 组装目录顶层，保留文件名 |
| `third_party/sqlite/sqlite3.h` | `sqlite3.h` |

多个模块映射到同一目标文件时会报告冲突。选配入口所需文件由 `OPTIONAL` 标记，按对应模式复制。SQLite 适配库、音频和其他宿主桥库各自构建，不参与上述目录合并。

### 添加或修改接口

- **修改已有实现**时，直接编辑职责目录中的源文件。对组装目录的修改在下次构建时不会保留。
- **新增运行时模块**时，先选择已有职责目录。需要新子目录时，登记到 `MODULES`。头文件和 `.inc` 随目录复制，新增的 `.c` 还需在相应编译单元清单中登记。编译器按文件主名生成对象文件，避免重复命名。
- **修改宿主接口**时，一并核对 C++ 导出、ArkTS 声明和调用点。动态库接口还需核对导出名与调用方的 `dlsym` 名称。
- **更新依赖**时，保留上游版本、许可与来源。适配代码留在对应的 `runtime/` 模块。
- **维护文档**时，说明当前接口、输入输出和适用条件。独立测试、分析材料、设备采集和逐次排障过程保存在仓库以外。被运行时直接调用的自检随所属模块维护。
