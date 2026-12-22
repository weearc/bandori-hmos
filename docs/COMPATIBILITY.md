# 兼容范围

| 项目 | 适配目标 |
| --- | --- |
| 宿主 | HarmonyOS NEXT，arm64-v8a |
| 应用模型 | Stage，ArkTS 与 N-API |
| 引擎 | Android Unity IL2CPP |
| 参考 APK | BanG Dream! 10.1.3，`com.bilibili.star.bili` |
| 运行环境 | 兼容层按需提供 DEX 执行、Android API 和原生接口 |
| 显示 | 宿主提供分辨率、密度和方向 |
| 内存页 | 参考 APK 中部分原生库要求 4 KB 页 |

宿主版本来自 [app.json5](../app/AppScope/app.json5)。游戏版本单独从 APK 读取。替换 APK 需要同步生成本地清单并核对 DEX、资源 ID 和原生库接口。参考版本以外的兼容性取决于实际使用的接口。

页大小约束来自原生库的段布局，与屏幕分辨率无关。宿主自身的链接对齐参数不能改变 APK 内原生库的布局。相关实现见 [页布局检查](../runtime/native/elf/page_geometry.c) 和 [显示接口](../runtime/android/view/display_runtime.c)。
