# 许可与第三方来源

项目原创代码由 weearc 以 [GNU Affero General Public License v3.0](../LICENSE) 发布。继承的文件保留原有版权声明和适用许可。代码按现状提供，具体条款见各许可证全文。

## 上游代码和依赖

| 组件 | 版本或来源 | 许可和记录 |
| --- | --- | --- |
| Project Lunaria | [上游版本与文件摘要](../runtime/vm/dvm/upstream.json) | [MPL-2.0](../runtime/vm/dvm/LICENSE)，适用于继承的 DEX 解释器文件。另见 [线程实现来源](../runtime/java/concurrent/thread-runtime-provenance.json) |
| PCRE2 | [10.45](../third_party/pcre2/provenance.json) | [PCRE2 许可](../third_party/pcre2/LICENCE.md)，保留 [COPYING](../third_party/pcre2/COPYING) 和 [作者信息](../third_party/pcre2/AUTHORS.md) |
| Mbed TLS | [3.6.7](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-3.6.7)，上游提交 `068ff080b369adfac81509f9b57b2afabaf82dc5` | [Apache-2.0 或 GPL-2.0-or-later](../third_party/mbedtls/LICENSE) |
| SQLite | [3.51.3 合并源码与文件摘要](../third_party/sqlite/provenance.json) | Public Domain，保留 [源码声明](../third_party/sqlite/sqlite3.c) |
| Mozilla 根证书集合 | curl 发布的 [CA bundle](https://curl.se/ca/cacert.pem) | [来源与摘要](../third_party/ca/mozilla-ca-bundle.json)，保留证书集合文件头 |

[third_party/](../third_party/) 保存构建所需的上游文件。宿主内的 [许可资源](../app/entry/src/main/resources/rawfile/sdktrace-license/) 随应用工程保留。

## 源码与本地内容

本仓库提供兼容层和构建工具。游戏名称和包名用于说明适配对象。游戏程序、图像、音频、商标及第三方 SDK 的权利属于各自权利人。

APK、DEX、游戏动态库、从本地 APK 生成的资源表、替换后的游戏图标、签名材料和账号数据均不应提交。构建得到的 HAP 会包含本地输入，项目源码的许可证不授予分发这些内容的权利。
