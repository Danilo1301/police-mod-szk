# Toda a logica fica no repositorio mod-compile-scripts
& "$PSScriptRoot/mod-compile-scripts/build-and-move.ps1" -ProjectPath $PSScriptRoot

Exit $LASTEXITCODE