# Compila o OnALL OBS em modo Release. Resultado: build\Release\onall-obs.dll
$ErrorActionPreference = 'Stop'
$raiz = $PSScriptRoot
$cmake = (Get-ChildItem "$raiz\.deps\cmake\*\bin\cmake.exe" | Select-Object -First 1).FullName
if (-not (Test-Path "$raiz\build\CMakeCache.txt")) {
    & $cmake -S $raiz -B "$raiz\build" -G 'Visual Studio 17 2022' -A x64
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
# O Windows às vezes recusa apagar um arquivo temporário do compilador ("Identificador inválido"):
# a compilação é incremental, então tentar de novo continua de onde parou.
$env:MSBUILDDISABLENODEREUSE = '1'
for ($vez = 1; $vez -le 4; $vez++) {
    $saida = & $cmake --build "$raiz\build" --config Release --parallel 2>&1
    $codigo = $LASTEXITCODE
    if ($codigo -eq 0 -or -not ($saida -match 'Identificador inv|Invalid handle')) { break }
    Write-Host "Compilador esbarrou num arquivo temporário; tentando de novo ($vez)..."
}
$saida | ForEach-Object { Write-Host $_ }
exit $codigo
