# 渲染图表：assets/diagrams/*.mmd -> assets/images/*.png
# 依赖 draw.io Desktop（本机路径见下），无网络要求。
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$drawio = 'C:\Users\lenovo\AppData\Local\Programs\draw.io\draw.io.exe'
if (-not (Test-Path $drawio)) { throw "未找到 draw.io：$drawio" }

$src = Join-Path $root 'assets\diagrams'
$dst = Join-Path $root 'assets\images'
New-Item -ItemType Directory -Force -Path $dst | Out-Null

Get-ChildItem $src -Filter *.mmd | ForEach-Object {
    $out = Join-Path $dst ($_.BaseName + '.png')
    & $drawio -x -f png --scale 3 -o $out $_.FullName | Out-Null
    if (Test-Path $out) {
        $kb = [math]::Round((Get-Item $out).Length / 1KB)
        Write-Output ("  {0} -> {1}  ({2} KB)" -f $_.Name, ($_.BaseName + '.png'), $kb)
    } else {
        Write-Output ("  {0} 渲染失败" -f $_.Name)
    }
}
Write-Output '图表渲染完成'
