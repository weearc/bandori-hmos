# 本地构建

使用 Windows、PowerShell、Python 3.10 以上版本和带有 HarmonyOS SDK、原生工具链及 Hvigor 的 DevEco Studio。以下命令从仓库根目录执行。编译目标为 arm64-v8a。

## 准备输入

指定本地 APK，使用同一份输入生成应用图标、资源清单和元数据。

```powershell
$env:BG_APK = (Resolve-Path -LiteralPath 'D:\path\to\game.apk').Path
python tools/prepare_from_apk.py --apk $env:BG_APK
if ($LASTEXITCODE -ne 0) { throw 'APK 准备失败' }
```

[准备脚本](../tools/prepare_from_apk.py) 将 APK 和 DEX 写入 `app/entry/src/main/resources/rawfile/sdkdex/`，将选定的游戏动态库写入 `app/entry/libs/arm64-v8a/`。

脚本从 Android 清单的 `android:icon` 引用中选择最高密度的可用 PNG，将相同的图标写入 `app/AppScope/resources/base/media/app_icon.png` 和 `app/entry/src/main/resources/base/media/app_icon.png`。应用和启动窗口均引用 `$media:app_icon`。这两个生成文件由 Git 忽略。解析失败时脚本会退出，只有显式指定 `--no-icon` 才会使用仓库中的占位图。

已准备好同一份 APK 的其他输入时，可单独更新图标，然后重新构建宿主。

```powershell
python tools/prepare_from_apk.py --apk $env:BG_APK --icon-only
```

## 编译运行时

```powershell
powershell -ExecutionPolicy Bypass -File tools\build_native.ps1
```

[原生构建入口](../tools/build_native.ps1) 依次编译 PCRE2、Mbed TLS、SQLite 适配库，生成应用元数据，组装常驻运行时并生成宿主资源清单。它复用 APK 准备阶段生成的游戏库，将 `libsdktrace.so` 和 `libgame_sqlite.so` 复制到宿主，并调用 [素材检查工具](../tools/verify_no_embedded_assets.py)。

工具默认使用 DevEco Studio 的标准安装位置。自定义安装时检查 [PowerShell 入口](../tools/build_native.ps1)、[PCRE2 编译](../tools/build_pcre2.py)、[Mbed TLS 编译](../tools/build_mbedtls.py) 和 [运行时编译](../tools/build_runtime.py) 中的 SDK 路径。

| 本地路径 | 用途 |
| --- | --- |
| `build/pcre2/`、`build/mbedtls/`、`build/sqlite/` | 依赖库、头文件与对象文件 |
| `build/generated/` | APK 索引、应用元数据与资源表报告 |
| `build/runtime/local-build/source/` | 默认原生构建的临时源码树 |
| `build/runtime/local-build/` | 原生库、对象文件和构建清单 |
| `app/entry/src/main/cpp/apk_payload_manifest.h` | 按本地 APK 生成的宿主头文件 |

运行时组装脚本拒绝覆盖已有输出目录。再次构建前将需要保留的输出移到仓外。更换 APK 时同步更新本地输入、资源表和清单，避免复用其他版本的文件。

应用默认开启年轻代 GC。已有的 `gc-collection-enabled` 值为 `0` 或上次回收中断时，GC 保持关闭。自动回收仅在应用退到后台、`onStop` 成功且内存达到阈值后触发。每次进入后台最多尝试一次。

本分支默认编译诊断版，包含逐指令统计、全堆与类表巡检、触摸跟踪和 GC 目录双查。运行时采集仍由各自的开关控制。诊断开销会影响时延和帧耗时，性能基线请使用 `master` 的普通版。

在本分支构建普通版时，先设置 `$env:BANDORI_DIAGNOSTICS = '0'`。设置为 `'1'` 或移除该环境变量后重新编译即可恢复诊断版。两种构建使用相同的后台 GC 策略。

可按需使用以下命令单独生成或核对输入。

```powershell
python tools/gen_assets.py --apk $env:BG_APK --no-embed
python tools/gen_apk_resource_table.py --apk $env:BG_APK --out build/generated/apk_resource_table.inc
python tools/gen_app_metadata.py --apk $env:BG_APK
python tools/gen_payload_manifest.py --apk $env:BG_APK
python tools/check_payload_manifest.py --apk $env:BG_APK
```

## 构建宿主

在 DevEco Studio 中打开 [app/](../app/)，使用项目的 `entry` 模块。已配置 Hvigor 命令行环境时也可执行以下命令。

```powershell
Push-Location app
try {
    hvigorw assembleHap --mode module -p product=default
} finally {
    Pop-Location
}
```

默认输出目录为 `app/entry/build/default/outputs/default/`。签名配置、证书和设备授权由本地开发者管理。

## 构建边界

- 运行时入口和选配组件由 [build_runtime.py](../tools/build_runtime.py) 的编译条件决定。宿主所需的配置文件、原生库和动态符号需要与所选构建模式匹配。
- 选配构建使用的外部文件可以通过 `BANDORI_LOCAL_INPUTS` 指向仓库外的目录。未指定时查找本地 `build/local/`。常规 APK 准备使用 `BG_APK`。
- [音频桥](../tools/build_audio.ps1) 和 [原生兼容库](../tools/build_compat.py) 有独立构建入口，输出到 `build/bridges/`。主脚本不会自动打包这些独立目标。
- 编译和打包分别验证构建阶段。应用能否启动和运行还取决于设备、APK 版本及运行时依赖。
