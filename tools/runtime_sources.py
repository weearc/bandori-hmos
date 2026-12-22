"""Map maintained runtime modules to the compiler's existing include layout."""

from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
RUNTIME = ROOT / "runtime"
BUILD = ROOT / "build"
GENERATED = BUILD / "generated"
THIRD_PARTY = ROOT / "third_party"

# Source files live with their owners. Only the disposable build tree is flat.
# Non-runtime targets (audio, bridges, SQLite adapter) have separate builds.
MODULES = (
    "vm/bootstrap", "vm/dvm", "vm/include", "vm/gc", "vm/memory", "vm/thread",
    "java/lang", "java/collections", "java/concurrent", "java/io", "java/util", "java/security",
    "android/app", "android/content", "android/package", "android/system", "android/view",
    "native/compat", "native/elf", "native/jni", "native/media", "native/window",
    "unity/input", "unity/player",
    "network/socket", "network/http", "network/tls",
    "storage/assets", "storage/sqlite", "diagnostics",
)
INCLUDE_LAYOUT = {"vm/dvm": "generated/dvm", "vm/include": "generated"}
# Copied by build_runtime.py only for the corresponding entry mode.
OPTIONAL = {
    "android/app/login_panel_bridge.c",
    "android/app/task6j_diagnosis.inc",
    "android/app/task6l_io_selftest.inc",
    "android/app/task6_login_probe.c",
    "vm/bootstrap/app_vm_owner.inc",
}


def runtime_sources() -> dict[Path, Path]:
    """Resolve the source for each compiler path without last-copy-wins overrides."""
    sources = {Path("sqlite3.h"): THIRD_PARTY / "sqlite/sqlite3.h"}
    for module in MODULES:
        folder = RUNTIME / module
        for src in sorted(folder.iterdir()):
            if not src.is_file() or src.suffix not in {".c", ".h", ".inc"}:
                continue
            if src.relative_to(RUNTIME).as_posix() in OPTIONAL:
                continue
            target = Path(INCLUDE_LAYOUT.get(module, "")) / src.name
            if target in sources:
                raise ValueError(f"Duplicate runtime input {target}: {sources[target]} and {src}")
            sources[target] = src
    return sources


def stage_runtime(destination: Path) -> None:
    """Create a private copy for compile-time transformations."""
    for relative, src in runtime_sources().items():
        target = destination / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, target)



# Translation units in link order. Native units use separate interposition flags.
CORE_UNITS = (
    "page_geometry.c", "leak_scope.c", "perf_attr.c", "gc_isolated_satb.c", "gc_generation.c",
    "generated/dvm/dvm.c", "generated/dvm/dex.c", "strict_runtime.c", "java_basics.c",
    "java_basics_test.c", "android_basics.c", "android_basics_test.c", "guest_profile.c",
    "collections.c", "collections_test.c", "next_arena.c", "thread_runtime.c",
    "thread_runtime_test.c", "executor_runtime.c", "numeric_runtime.c",
    "numeric_runtime_test.c", "sqlite_runtime.c", "activity_runtime.c", "view_state_runtime.c",
    "window_attributes.c", "display_runtime.c", "surface_view_runtime.c", "theme_runtime.c",
    "layout_params_runtime.c", "unity_view_mount.c", "egl_window_runtime.c",
    "java_log_runtime.c", "enum_runtime.c", "foundation_test.c", "throwable_reference.c",
    "package_metadata.c", "asset_reader.c", "string_runtime.c", "json_runtime.c",
    "file_runtime.c", "prefs_runtime.c", "reflection_runtime.c", "array_runtime.c",
    "list_views.c", "platform_runtime.c", "object_runtime.c", "proxy_runtime.c",
    "socket_runtime.c", "set_runtime.c", "exception_hierarchy.c", "cert_runtime.c",
    "ssl_runtime.c", "tls_client.c", "trust.c", "fixture_selftest.c", "cert_objects.c",
    "tls_loopback_selftest.c", "surface_runtime.c", "native_window_jni.c",
    "android_sensor_shim.c", "android_looper_shim.c", "android_property_shim.c",
    "cert_selftest.c", "system_properties.c", "security_provider.c", "discovery_runtime.c",
    "small_boxes.c", "battery_runtime.c", "battery_runtime_test.c", "application_lifecycle.c",
    "sdk_init.c", "io_runtime.c", "lrucache_runtime.c", "latch_runtime.c", "executor_extras.c",
    "thread_extras.c", "bundle_runtime.c", "intent_runtime.c", "uri_runtime.c",
    "content_runtime.c", "network_runtime.c", "apk_signature_runtime.c", "runtime_contract.c",
    "jni_util.c", "jni_handles.c", "jni_bridge.c", "native_loader.c", "elf_loader.c",
    "elf_loader_probe.c", "android_dlfcn.c", "android_dlfcn_probe.c", "window_runtime.c",
    "device_runtime.c", "observable_runtime.c", "toast_runtime.c", "view_runtime.c",
    "weak_runtime.c", "date_runtime.c", "simple_date_format.c", "reentrant_lock.c",
    "intent_filter_runtime.c", "locale_list.c", "priority_queue.c", "random_access_file.c",
    "jce_runtime.c", "system_runtime.c", "android_os.c", "concurrent_runtime.c",
    "android_util.c",
)

MEDIA_UNITS = (
    "media_format.c", "media_extractor.c", "media_backend_probe.c", "media_codec.c",
    "media_codec_probe.c",
)

ABI_UNITS = (
    "jni_forname_selftest.c", "jni_activity_selftest.c", "native_fault_probe.c",
    "native_asset_bridge.c", "native_assets_backend.c", "android_semaphore_shim.c",
    "android_signal_shim.c", "android_abi_probe.c", "android_stdio_shim.c",
    "android_stdio_probe.c", "native_main_load_probe.c", "unity_player_probe.c",
)
