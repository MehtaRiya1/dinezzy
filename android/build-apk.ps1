param(
  [string]$SdkRoot = "$env:LOCALAPPDATA\Android\Sdk",
  [string]$JavaHome = "C:\Program Files\Android\Android Studio\jbr",
  [string]$BuildToolsVersion = "36.0.0",
  [string]$PlatformVersion = "android-36"
)

$ErrorActionPreference = "Stop"

$ProjectDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot = Split-Path -Parent $ProjectDir
$AppDir = Join-Path $ProjectDir "app\src\main"
$BuildDir = Join-Path $ProjectDir "build"
$SigningDir = Join-Path $ProjectDir ".signing"
$Keystore = Join-Path $SigningDir "dinezzy-persistent.keystore"
$GenDir = Join-Path $BuildDir "gen"
$ClassesDir = Join-Path $BuildDir "classes"
$DexDir = Join-Path $BuildDir "dex"
$ResCompiled = Join-Path $BuildDir "res-compiled.zip"
$UnalignedApk = Join-Path $BuildDir "app-unaligned.apk"
$AlignedApk = Join-Path $BuildDir "app-aligned.apk"

$OutputApk = Join-Path $RepoRoot "releases\smart-restaurant-ecosystem.apk"
$DinezzyReleaseApk = Join-Path $RepoRoot "releases\dinezzy-app-v2.1.apk"
$PublicApk = Join-Path $RepoRoot "public\downloads\smart-restaurant-ecosystem.apk"
$DinezzyPublicApk = Join-Path $RepoRoot "reference\dinezzy\public\downloads\dinezzy-smart-restaurant.apk"
$DinezzyVersionedPublicApk = Join-Path $RepoRoot "reference\dinezzy\public\downloads\dinezzy-app-v2.1.apk"

$BuildTools = Join-Path $SdkRoot "build-tools\$BuildToolsVersion"
$PlatformJar = Join-Path $SdkRoot "platforms\$PlatformVersion\android.jar"

$Aapt2 = Join-Path $BuildTools "aapt2.exe"
$D8 = Join-Path $BuildTools "d8.bat"
$ZipAlign = Join-Path $BuildTools "zipalign.exe"
$ApkSigner = Join-Path $BuildTools "apksigner.bat"
$Javac = Join-Path $JavaHome "bin\javac.exe"
$Keytool = Join-Path $JavaHome "bin\keytool.exe"

foreach ($tool in @($Aapt2, $D8, $ZipAlign, $ApkSigner, $Javac, $Keytool, $PlatformJar)) {
  if (-not (Test-Path $tool)) {
    throw "Required Android build tool not found: $tool"
  }
}

Write-Host "Cleaning build directory (preserving persistent signing keystore)..."
if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir }
New-Item -ItemType Directory -Force -Path $GenDir, $ClassesDir, $DexDir, $SigningDir, (Split-Path $OutputApk), (Split-Path $PublicApk), (Split-Path $DinezzyPublicApk) | Out-Null

$env:JAVA_HOME = $JavaHome
$env:PATH = "$JavaHome\bin;$env:PATH"

Write-Host "1/6 Compiling resources with aapt2..."
& $Aapt2 compile --dir (Join-Path $AppDir "res") -o $ResCompiled
if ($LASTEXITCODE -ne 0) { throw "aapt2 compile failed" }

Write-Host "2/6 Linking APK resources (applicationId = com.dinezzy.smartrestaurant)..."
& $Aapt2 link `
  -I $PlatformJar `
  --manifest (Join-Path $AppDir "AndroidManifest.xml") `
  --rename-manifest-package com.dinezzy.smartrestaurant `
  --java $GenDir `
  -o $UnalignedApk `
  $ResCompiled `
  --auto-add-overlay
if ($LASTEXITCODE -ne 0) { throw "aapt2 link failed" }

Write-Host "3/6 Compiling Java sources..."
$JavaSources = @()
$JavaSources += Get-ChildItem -Recurse -Filter "*.java" (Join-Path $AppDir "java") | ForEach-Object { $_.FullName }
$JavaSources += Get-ChildItem -Recurse -Filter "*.java" $GenDir | ForEach-Object { $_.FullName }

& $Javac --release 11 -classpath $PlatformJar -d $ClassesDir $JavaSources
if ($LASTEXITCODE -ne 0) { throw "javac failed" }

Write-Host "4/6 Converting bytecode to DEX with d8 (min-api 24)..."
$ClassFiles = Get-ChildItem -Recurse -Filter "*.class" $ClassesDir | ForEach-Object { $_.FullName }
& $D8 --lib $PlatformJar --min-api 24 --output $DexDir $ClassFiles
if ($LASTEXITCODE -ne 0) { throw "d8 failed" }

Write-Host "5/6 Packaging classes.dex & assets (POSIX '/') and aligning APK..."
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::Open($UnalignedApk, [System.IO.Compression.ZipArchiveMode]::Update)

$dexEntry = $zip.CreateEntry("classes.dex", [System.IO.Compression.CompressionLevel]::Optimal)
$dexStream = $dexEntry.Open()
$dexBytes = [System.IO.File]::ReadAllBytes((Join-Path $DexDir "classes.dex"))
$dexStream.Write($dexBytes, 0, $dexBytes.Length)
$dexStream.Close()

$AssetsRoot = (Resolve-Path (Join-Path $AppDir "assets")).Path
Get-ChildItem -Recurse -File $AssetsRoot | ForEach-Object {
  $rel = $_.FullName.Substring($AssetsRoot.Length).TrimStart('\', '/').Replace('\', '/')
  $entryName = "assets/$rel"
  $existing = $zip.GetEntry($entryName)
  if ($existing) { $existing.Delete() }
  $entry = $zip.CreateEntry($entryName, [System.IO.Compression.CompressionLevel]::Optimal)
  $stream = $entry.Open()
  $bytes = [System.IO.File]::ReadAllBytes($_.FullName)
  $stream.Write($bytes, 0, $bytes.Length)
  $stream.Close()
  Write-Host "  + Packaged $entryName ($($bytes.Length) bytes)"
}

$zip.Dispose()

& $ZipAlign -f -p 4 $UnalignedApk $AlignedApk
if ($LASTEXITCODE -ne 0) { throw "zipalign failed" }

Write-Host "6/6 Signing APK with persistent keystore (v1 + v2 + v3 enabled)..."
if (-not (Test-Path $Keystore)) {
  Write-Host "  Generating persistent keystore at $Keystore (reused across all future builds)..."
  & $Keytool -genkeypair -v `
    -keystore $Keystore `
    -alias dinezzykey `
    -storepass dinezzy2026 `
    -keypass dinezzy2026 `
    -keyalg RSA `
    -keysize 2048 `
    -validity 10000 `
    -dname "CN=Dinezzy Smart Restaurant,O=Bundals New LJ Hackathon,C=IN" | Out-Null
  if ($LASTEXITCODE -ne 0) { throw "keytool failed" }
} else {
  Write-Host "  Reusing persistent keystore: $Keystore"
}

& $ApkSigner sign `
  --ks $Keystore `
  --ks-key-alias dinezzykey `
  --ks-pass pass:dinezzy2026 `
  --key-pass pass:dinezzy2026 `
  --min-sdk-version 24 `
  --v1-signing-enabled true `
  --v2-signing-enabled true `
  --v3-signing-enabled true `
  --out $OutputApk `
  $AlignedApk
if ($LASTEXITCODE -ne 0) { throw "apksigner sign failed" }

Copy-Item -Force $OutputApk $DinezzyReleaseApk
Copy-Item -Force $OutputApk $PublicApk
Copy-Item -Force $OutputApk $DinezzyPublicApk
Copy-Item -Force $OutputApk $DinezzyVersionedPublicApk

Write-Host "Verifying signed APK (v1 + v2 + v3)..."
& $ApkSigner verify --verbose --print-certs $DinezzyReleaseApk
if ($LASTEXITCODE -ne 0) { throw "apksigner verify failed" }

Write-Host "Verifying alignment (zipalign -c 4)..."
& $ZipAlign -c 4 $DinezzyReleaseApk
if ($LASTEXITCODE -ne 0) { throw "zipalign verify failed" }

Write-Host "Verifying POSIX ZIP paths and offline asset presence..."
$verifyZip = [System.IO.Compression.ZipFile]::OpenRead($DinezzyReleaseApk)
try {
  $badEntries = $verifyZip.Entries | Where-Object { $_.FullName -like "*\*" }
  if ($badEntries) {
    throw "APK contains invalid backslash path entries: $($badEntries.FullName -join ', ')"
  }
  $offlineEntry = $verifyZip.GetEntry("assets/offline/index.html")
  if (-not $offlineEntry -or $offlineEntry.Length -eq 0) {
    throw "Missing required APK asset: assets/offline/index.html"
  }
  Write-Host "Verified entry: $($offlineEntry.FullName) ($($offlineEntry.Length) bytes, ZERO backslash paths)"
} finally {
  $verifyZip.Dispose()
}

$SizeKB = [math]::Round((Get-Item $DinezzyReleaseApk).Length / 1KB, 1)
Write-Host "APK manifest summary (aapt2 dump badging):"
& $Aapt2 dump badging $DinezzyReleaseApk | Select-Object -First 15
Write-Host "SUCCESS: Built and verified $DinezzyReleaseApk ($SizeKB KB)"
Write-Host "Versioned download URL: http://10.237.124.2:3000/downloads/dinezzy-app-v2.1.apk"
