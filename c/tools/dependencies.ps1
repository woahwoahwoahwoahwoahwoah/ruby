$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$deps = Join-Path $root '.deps'
New-Item -ItemType Directory -Path $deps -Force | Out-Null

function Get-VerifiedArchive([string]$Uri,[string]$Name,[string]$Hash) {
    $path = Join-Path $deps $Name
    if (-not (Test-Path -LiteralPath $path)) {
        curl.exe --fail --location --retry 3 $Uri --output $path
        if ($LASTEXITCODE -ne 0) { throw "Download failed for $Name" }
    }
    if ((Get-FileHash -LiteralPath $path).Hash -ne $Hash) { throw "Unexpected checksum for $Name" }
}

Get-VerifiedArchive 'https://github.com/opencv/opencv/releases/download/4.12.0/opencv-4.12.0-windows.exe' 'opencv.exe' 'B753B14D880B9BC8D89D6ACD3B665C040BAEC0211078435432FCAE117DB707AF'
Get-VerifiedArchive 'https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.23.2/microsoft.ml.onnxruntime.1.23.2.nupkg' 'ort.zip' '25FE172F7FCDF34F2B5B02C8B997F6B88ABC282956849D4AF4335AF23D0C4E4A'
if ((Get-FileHash (Join-Path $root 'assets/chess-tiles-v2.onnx')).Hash -ne '883F6A8E639E6D6B6399B3FDA0508AD772E3C6F9CEFA2E678A13F27B9FA6248D') {
    throw 'Unexpected model checksum'
}
Push-Location $deps
try {
    if (-not (Test-Path 'opencv/build/x64/vc16/bin/opencv_world4120d.dll')) {
        cmake -E tar xf opencv.exe opencv/build/include opencv/build/etc/licenses opencv/build/LICENSE opencv/build/x64/vc16/lib opencv/build/x64/vc16/bin/opencv_world4120.dll opencv/build/x64/vc16/bin/opencv_world4120d.dll
        if ($LASTEXITCODE -ne 0) { throw 'OpenCV extraction failed' }
    }
    New-Item -ItemType Directory -Path ort -Force | Out-Null
    Set-Location ort
    if (-not (Test-Path 'runtimes/win-x64/native/onnxruntime.dll')) {
        cmake -E tar xf ../ort.zip build/native/include runtimes/win-x64/native LICENSE ThirdPartyNotices.txt
        if ($LASTEXITCODE -ne 0) { throw 'ONNX Runtime extraction failed' }
    }
} finally {
    Pop-Location
}
