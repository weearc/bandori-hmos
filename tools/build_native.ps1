# Build the native runtime (libsdktrace.so) for the app/ project.
# Usage: powershell -ExecutionPolicy Bypass -File tools\build_native.ps1
$ErrorActionPreference = 'Stop'

# Native SDK path used by the SQLite adapter.
$SDK = 'C:/Program Files/Huawei/DevEco Studio/sdk/default/openharmony/native'

$repo = Split-Path -Parent $PSScriptRoot
$clang = Join-Path $SDK 'llvm/bin/clang.exe'
if (-not (Test-Path $clang)) { throw ('clang not found: ' + $clang + ' (edit $SDK at the top of this script)') }

Push-Location $repo
try {
    Write-Host '=== 1/4 PCRE2 (UTF-16) ===' -ForegroundColor Cyan
    python tools/build_pcre2.py
    if ($LASTEXITCODE -ne 0) { throw 'PCRE2 build failed' }

    Write-Host '=== 2/4 mbedTLS 3.6.7 ===' -ForegroundColor Cyan
    python tools/build_mbedtls.py
    if ($LASTEXITCODE -ne 0) { throw 'mbedTLS build failed' }

    Write-Host '=== 3/4 SQLite adapter ===' -ForegroundColor Cyan
    New-Item -ItemType Directory -Force -Path build/sqlite | Out-Null
    $sysroot = '--sysroot=' + $SDK + '/sysroot'
    $inc = @('-Ithird_party/sqlite','-Iruntime/storage/sqlite/adapter','-Iruntime/vm/include','-Iruntime/vm/dvm')
    & $clang '--target=aarch64-linux-ohos' $sysroot '-std=gnu11' '-O2' '-fPIC' @inc '-c' 'third_party/sqlite/sqlite3.c' '-o' 'build/sqlite/sqlite3.o'
    if ($LASTEXITCODE -ne 0) { throw 'sqlite3.o build failed' }
    & $clang '--target=aarch64-linux-ohos' $sysroot '-std=gnu11' '-O2' '-fPIC' @inc '-c' 'runtime/storage/sqlite/adapter/game_sqlite.c' '-o' 'build/sqlite/game_sqlite.o'
    if ($LASTEXITCODE -ne 0) { throw 'game_sqlite.o build failed' }
    & $clang '--target=aarch64-linux-ohos' $sysroot '-shared' 'build/sqlite/sqlite3.o' 'build/sqlite/game_sqlite.o' '-lpthread' '-ldl' '-lm' '-o' 'build/sqlite/libgame_sqlite.so'
    if ($LASTEXITCODE -ne 0) { throw 'SQLite adapter build failed' }

    Write-Host '=== app metadata (generated from your APK) ===' -ForegroundColor Cyan
    python tools/gen_app_metadata.py
    if ($LASTEXITCODE -ne 0) { throw 'app metadata generation failed (set BG_APK or pass --apk)' }

    Write-Host '=== 4/4 Assemble libsdktrace.so ===' -ForegroundColor Cyan
    $env:TLS_CANDIDATE_DIR = 'local-build'
    # EntryAbility owns the persistent VM and its background GC window.
    $env:UNITY_BOOTSTRAP_PROBE = '1'
    $env:UNITY_PLAYER_PROBE = '1'
    $env:TASK7_LOGIN_PANEL = '1'
    python tools/build_runtime.py
    if ($LASTEXITCODE -ne 0) { throw 'libsdktrace.so assembly failed' }

    $so = 'build/runtime/local-build/libsdktrace.so'
    if (-not (Test-Path $so)) { throw ('artifact missing: ' + $so) }

    Write-Host '=== payload manifest (generated locally from your APK) ===' -ForegroundColor Cyan
    python tools/gen_payload_manifest.py
    if ($LASTEXITCODE -ne 0) { throw 'apk_payload_manifest.h generation failed (set BG_APK or pass --apk)' }

    $libs = Join-Path $repo 'app/entry/libs/arm64-v8a'
    New-Item -ItemType Directory -Force -Path $libs | Out-Null
    Copy-Item $so $libs -Force
    Copy-Item 'build/runtime/local-build/libgame_sqlite.so' $libs -Force
    $target = Join-Path $libs 'libsdktrace.so'
    $hash = (Get-FileHash $target -Algorithm SHA256).Hash.ToLower()
    $size = (Get-Item $target).Length
    Write-Host ('DONE: ' + $target + '  ' + $size + ' bytes  sha256=' + $hash) -ForegroundColor Green

    Write-Host '=== compliance self check ===' -ForegroundColor Cyan
    python tools/verify_no_embedded_assets.py app/entry/libs/arm64-v8a/libsdktrace.so
    if ($LASTEXITCODE -ne 0) { throw 'runtime still carries embedded game assets; rebuild with embedding disabled' }
}
finally { Pop-Location }
