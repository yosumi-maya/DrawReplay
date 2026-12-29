$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot
$qt = '.deps\Qt\6.8.3\msvc2022_64'
$out = 'dist\DrawReplay'
if (!(Test-Path build\CMakeCache.txt)) {
  cmake -S . -B build -G 'Visual Studio 17 2022' -A x64
  if ($LASTEXITCODE) { throw "CMake configuration failed" }
}
cmake --build build --config Release --parallel 6
if ($LASTEXITCODE) { throw "Build failed" }
function Install-LocalFile($source,$target) {
  $item = Get-Item $source
  if (!(Test-Path $target) -or (Get-Item $target).LastWriteTimeUtc -ne $item.LastWriteTimeUtc) {
    Copy-Item -LiteralPath $item.FullName -Destination $target
  }
}
foreach ($folder in 'platforms','imageformats','tls','translations','examples','licenses') {
 New-Item -Type Directory -Force -Path "$out\$folder" | Out-Null
}
foreach ($lib in 'Core','Gui','Widgets','Network','Concurrent','Svg') {
  Install-LocalFile "$qt\bin\Qt6$lib.dll" "$out\Qt6$lib.dll"
}
foreach ($plugin in 'platforms\qwindows','platforms\qoffscreen','imageformats\qjpeg','imageformats\qgif','imageformats\qico','tls\qschannelbackend') {
  Install-LocalFile "$qt\plugins\$plugin.dll" "$out\$plugin.dll"
}
Install-LocalFile "$qt\translations\qtbase_zh_CN.qm" "$out\translations\qtbase_zh_CN.qm"
Install-LocalFile '.deps\opencv\build\x64\vc16\bin\opencv_world4110.dll' "$out\opencv_world4110.dll"
Install-LocalFile '.deps\opencv\LICENSE.txt' "$out\licenses\OpenCV.txt"
Install-LocalFile '.deps\tools\Lib\site-packages\imageio_ffmpeg\binaries\ffmpeg-*.exe' "$out\ffmpeg.exe"
Install-LocalFile 'examples\Summer-Breeze.png' "$out\examples\Summer-Breeze.png"
$crt = Get-ChildItem 'C:\Program Files*\Microsoft Visual Studio\2022\*\VC\Redist\MSVC\*\x64\Microsoft.VC143.CRT' | Sort-Object FullName | Select-Object -Last 1
if ($crt) { Get-ChildItem -LiteralPath $crt.FullName -Filter '*.dll' | ForEach-Object { Install-LocalFile $_.FullName "$out\$($_.Name)" } }
if (Test-Path README.md) { Copy-Item README.md $out }
if (Test-Path licenses) { Copy-Item licenses\* "$out\licenses" }
$skillDir = "dist/skills/draw-timelapse"
New-Item -ItemType Directory -Force -Path $skillDir | Out-Null
Copy-Item 'skills/draw-timelapse/*' $skillDir -Recurse -Force
Copy-Item -LiteralPath "说明.txt" -Destination dist
