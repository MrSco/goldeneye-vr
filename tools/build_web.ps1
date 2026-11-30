param(
    [string]$BuildDir = "build-web",
    [string]$BuildType = "RelWithDebInfo",
    [string]$EmsdkDir = $(if ($env:EMSDK) { $env:EMSDK } else { Join-Path $env:USERPROFILE "emsdk" }),
    [switch]$Clean   # wipe the build dir first (a fresh configure, e.g. when switching build types)
)

$ErrorActionPreference = "Stop"

if ($Clean -and (Test-Path $BuildDir)) {
    Remove-Item -Recurse -Force $BuildDir
}

if (-not (Test-Path (Join-Path $EmsdkDir "emsdk_env.ps1")) -and -not (Test-Path (Join-Path $EmsdkDir "emsdk_env.bat"))) {
    throw "Emscripten SDK not found at $EmsdkDir. Set -EmsdkDir or install emsdk."
}

& (Join-Path $EmsdkDir "emsdk_env.ps1")

emcmake cmake -B $BuildDir -G Ninja -DGEVR_PLATFORM=web "-DCMAKE_BUILD_TYPE=$BuildType"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

cmake --build $BuildDir
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Web build complete: $BuildDir\gevr.js + $BuildDir\gevr.wasm"
Write-Host "Run locally with: python tools/serve_web.py $BuildDir 8080"
