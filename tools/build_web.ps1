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

# started from Git Bash, emsdk_env sees MSYSTEM and sets POSIX paths, which pwsh cannot run (emcmake not found)
Remove-Item Env:MSYSTEM -ErrorAction SilentlyContinue
& (Join-Path $EmsdkDir "emsdk_env.ps1")

emcmake cmake -B $BuildDir -G Ninja -DGEVR_PLATFORM=web "-DCMAKE_BUILD_TYPE=$BuildType"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$log = Join-Path $BuildDir "build-web.log"
# through cmd: Windows PowerShell's Stop preference turns a native tool's stderr into an error
cmd /c "cmake --build `"$BuildDir`" > `"$log`" 2>&1"
$built = $LASTEXITCODE
Get-Content $log
if ($built -ne 0) { exit $built }

# A call whose signature differs from the function's (an undeclared function, a stale
# prototype) links in WebAssembly as a trap: the game dies the first time it runs. The
# linker only warns, so the build fails here. Fix: python tools/gevr_wasm_signatures.py <log> --write
$mismatch = Select-String -Path $log -Pattern "function signature mismatch: (\w+)" | ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique
if ($mismatch) {
    Write-Host "Calls with the wrong signature (they trap in WebAssembly): $($mismatch -join ', ')"
    Write-Host "Fix: python tools/gevr_wasm_signatures.py $log --write"
    exit 1
}

Write-Host "Web build complete: $BuildDir\gevr.js + $BuildDir\gevr.wasm"
Write-Host "Run locally with: python tools/serve_web.py $BuildDir 8080"
