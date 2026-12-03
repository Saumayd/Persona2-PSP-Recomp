param(
    [string]$Dump,
    [string]$Saves,
    [string]$Patches = "",
    [string]$PythonDecryptScript,
    [string]$PythonDecryptInterpreter,
    [string]$WorkRoot = (Join-Path $env:LOCALAPPDATA "Persona2Recompiler"),
    [switch]$BootstrapOnly,
    [switch]$ForcePortable
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$env:PYTHONUTF8 = "1"
$work = [IO.Path]::GetFullPath($WorkRoot)
$cache = Join-Path $work "Downloads"
$managed = Join-Path $work "Toolchain"
$manifest = Get-Content (Join-Path $PSScriptRoot "setup_sources.json") -Raw | ConvertFrom-Json
$tar = Join-Path $env:SystemRoot "System32/tar.exe"
$curl = Join-Path $env:SystemRoot "System32/curl.exe"

function Test-Asset([string]$Path, [string]$Digest) {
    return (Test-Path -LiteralPath $Path -PathType Leaf) -and
           ((Get-FileHash -LiteralPath $Path).Hash -eq $Digest)
}

function Get-Asset([string]$Key, [string]$FileName) {
    $asset = $manifest.$Key
    $file = Join-Path $cache $FileName
    if (Test-Asset $file $asset.sha256) { return $file }
    $partial = "$file.$PID.partial"
    try {
        Write-Host "Downloading $Key"
        & $curl --fail --silent --show-error --location --retry 2 --max-time 180 $asset.url --output $partial
        if ($LASTEXITCODE -ne 0 -or -not (Test-Asset $partial $asset.sha256)) {
            throw "Could not download and verify $Key."
        }
        Move-Item -LiteralPath $partial -Destination $file -Force
        return $file
    } finally {
        if (Test-Path -LiteralPath $partial) { Remove-Item -LiteralPath $partial }
    }
}

function Expand-Tool([string]$Key, [string]$FileName, [string]$Destination, [string]$Executable) {
    if (Test-Path -LiteralPath $Executable -PathType Leaf) { return }
    $archive = Get-Asset $Key $FileName
    New-Item -ItemType Directory -Force $Destination | Out-Null
    & $tar -xf $archive -C $Destination
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $Executable -PathType Leaf)) {
        throw "Unable to unpack $Key."
    }
}

function Command-Path([string]$Command) {
    $item = Get-Command $Command -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($item) { return $item.Source }
    return ""
}

function Has-Compiler([string]$Prefix) {
    return (Test-Path "$Prefix/bin/g++.exe") -and (Test-Path "$Prefix/bin/gcc.exe") -and
           (Test-Path "$Prefix/bin/glslangValidator.exe") -and (Test-Path "$Prefix/bin/spirv-cross.exe") -and
           (Test-Path "$Prefix/lib/libavcodec.dll.a") -and (Test-Path "$Prefix/bin/python.exe")
}

function Install-Portables([string]$Directory) {
    $lockFile = Join-Path $PSScriptRoot "setup_ucrt_packages.json"
    $packages = ConvertFrom-Json (Get-Content -LiteralPath $lockFile -Raw)
    $revision = (Get-FileHash -LiteralPath $lockFile).Hash.Substring(0, 16).ToLowerInvariant()
    $destination = Join-Path $Directory $revision
    $prefix = Join-Path $destination "ucrt64"
    if ((Has-Compiler $prefix) -and (Test-Path "$prefix/bin/cmake.exe") -and
        (Test-Path "$prefix/bin/ninja.exe") -and (Test-Path "$prefix/lib/cmake/SDL3/SDL3Config.cmake")) {
        return $prefix
    }

    Write-Host "##step|9|Downloading the verified Windows compiler and libraries"
    $downloads = Join-Path $cache "ucrt64"
    New-Item -ItemType Directory -Force $downloads | Out-Null
    $pending = @()
    foreach ($package in $packages) {
        if ($package.file -notmatch '^mingw-w64-ucrt-x86_64-[a-zA-Z0-9.+_~-]+\.pkg\.tar\.zst$') {
            throw "Invalid filename in the Windows toolchain manifest."
        }
        if (-not (Test-Asset (Join-Path $downloads $package.file) $package.sha256)) { $pending += $package }
    }
    if ($pending.Count) {
        $config = Join-Path $downloads "curl-$PID.txt"
        $lines = foreach ($package in $pending) {
            'url = "https://repo.msys2.org/mingw/ucrt64/' + $package.file + '"'
            'output = "' + $package.file + '.partial"'
        }
        Set-Content -LiteralPath $config -Value $lines -Encoding Ascii
        Push-Location -LiteralPath $downloads
        try {
            & $curl --parallel --parallel-max 8 --fail --silent --show-error --location --retry 2 --max-time 180 --config $config
            foreach ($package in $pending) {
                $partial = $package.file + ".partial"
                if (-not (Test-Asset $partial $package.sha256)) {
                    $mirror = "https://mirror.msys2.org/mingw/ucrt64/" + $package.file
                    & $curl --fail --silent --show-error --location --retry 2 --max-time 120 $mirror --output $partial
                }
                if (-not (Test-Asset $partial $package.sha256)) {
                    throw "Could not download and verify $($package.file)."
                }
                Move-Item -LiteralPath $partial -Destination $package.file -Force
            }
        } finally {
            Pop-Location
            Remove-Item -LiteralPath $config
        }
    }

    Write-Host "##step|13|Unpacking the Windows compiler and libraries"
    $staging = "$destination.staging"
    New-Item -ItemType Directory -Force $staging | Out-Null
    foreach ($package in $packages) {
        & $tar -xf (Join-Path $downloads $package.file) -C $staging --exclude .BUILDINFO --exclude .MTREE --exclude .PKGINFO --exclude .INSTALL
        if ($LASTEXITCODE -ne 0) { throw "Unable to unpack $($package.file)." }
    }
    $candidate = Join-Path $staging "ucrt64"
    if (-not (Has-Compiler $candidate) -or -not (Test-Path "$candidate/lib/cmake/SDL3/SDL3Config.cmake")) {
        throw "The portable setup is missing a compiler or SDL3."
    }
    Move-Item -LiteralPath $staging -Destination $destination
    return $prefix
}

function Invoke-Setup {
    Write-Output "##step|5|Preparing Windows build tools"
    $ucrt = ""
    $cmake = ""
    $ninja = ""
    $sdl = ""
    if (-not $ForcePortable) {
        $global = "C:\msys64\ucrt64"
        $localCmake = Command-Path "cmake.exe"
        $localNinja = Command-Path "ninja.exe"
        $sdlCandidates = @("$global/lib/cmake/SDL3", "$global/cmake")
        $sdkRoot = Join-Path $env:USERPROFILE "Projects\deps"
        if (Test-Path -LiteralPath $sdkRoot) {
            $sdlCandidates += Get-ChildItem -LiteralPath $sdkRoot -Directory -Filter "SDL3-*" |
                Sort-Object Name -Descending | ForEach-Object { Join-Path $_.FullName "cmake" }
        }
        $localSdl = $sdlCandidates | Where-Object { Test-Path "$_/SDL3Config.cmake" } | Select-Object -First 1
        $hasCrypto = Test-Path "$global/lib/python*/site-packages/Crypto/Cipher/AES.py"
        if ((Has-Compiler $global) -and $localCmake -and $localNinja -and $localSdl -and
            ((($Patches -split ",") -notcontains "ep-hd") -or $hasCrypto)) {
            $ucrt = $global
            $cmake = $localCmake
            $ninja = $localNinja
            $sdl = $localSdl
        }
    }
    if (-not $ucrt) {
        $ucrt = Install-Portables $managed
        $cmake = "$ucrt/bin/cmake.exe"
        $ninja = "$ucrt/bin/ninja.exe"
        $sdl = "$ucrt/lib/cmake/SDL3"
    }

    $env:Path = "$ucrt\bin;" + $env:Path
    $psp = Join-Path $managed "pspdecrypt/pspdecrypt.exe"
    $dxc = Join-Path $managed "dxc/bin/x64/dxc.exe"
    if ($PythonDecryptScript) {
        if (-not $PythonDecryptInterpreter) { throw "Select a Python interpreter for the local decryptor." }
        $decrypt = @("--python-decrypt-script", $PythonDecryptScript, "--python-decrypt-interpreter", $PythonDecryptInterpreter)
    } else {
        Expand-Tool "pspdecrypt" "pspdecrypt.zip" (Split-Path $psp) $psp
        $decrypt = @("--pspdecrypt", $psp)
    }
    Expand-Tool "dxc" "dxc.zip" (Join-Path $managed "dxc") $dxc
    $delta = ""
    if (($Patches -split ",") -contains "undub") {
        $delta = Join-Path $managed "xdelta/xdelta3-3.2.2-windows-x86_64/xdelta3.exe"
        Expand-Tool "xdelta" "xdelta.zip" (Join-Path $managed "xdelta") $delta
    }

    if ($BootstrapOnly) {
        Write-Output "Tools ready under $ucrt"
        return
    }
    if (-not $Dump) { throw "Select a PSP ISO to build." }
    $arguments = @(
        (Join-Path $PSScriptRoot "setup_build.py"), "--dump", $Dump, "--work", $work, "--cmake", $cmake,
        "--ninja", $ninja, "--ucrt", $ucrt, "--sdl", $sdl, "--dxc", $dxc
    )
    $arguments += $decrypt
    if ($Saves) { $arguments += @("--saves", $Saves) }
    if ($Patches) { $arguments += @("--patches", $Patches) }
    if ($delta) { $arguments += @("--xdelta", $delta) }
    & "$ucrt/bin/python.exe" @arguments
    exit $LASTEXITCODE
}

New-Item -ItemType Directory -Force $cache, $managed | Out-Null
try {
    $setupLock = [IO.File]::Open((Join-Path $work ".setup.lock"), "OpenOrCreate", "ReadWrite", "None")
} catch [IO.IOException] {
    throw "A Persona 2 build is already using this build folder."
}
try { Invoke-Setup } finally { $setupLock.Dispose() }
