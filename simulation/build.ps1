$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force .run | Out-Null
    Copy-Item -LiteralPath '../firmware/smart_pet_feeder/smart_pet_feeder.ino' -Destination .run/sketch.ino
    Copy-Item -LiteralPath arduino/simulation_config.h -Destination .run/secrets.h
    $gcc = Get-Command g++ -ErrorAction SilentlyContinue
    if ($gcc) {
        & $gcc.Source -std=c++20 -O2 -pthread -Iarduino firmware.cpp -o .run/firmware.exe
    } else {
        $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
        if (!(Test-Path $vswhere)) { throw 'Can g++ hoac Visual Studio C++ Build Tools.' }
        $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if (!$vs) { throw 'Can Visual Studio C++ Build Tools (x64).' }
        $vsDev = Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
        cmd.exe /d /c ('call "' + $vsDev + '" -no_logo -arch=x64 && cl /nologo /std:c++20 /EHsc /O2 /Iarduino /Fo.run\firmware.obj /Fe.run\firmware.exe firmware.cpp')
    }
    if ($LASTEXITCODE -ne 0) { throw "Bien dich firmware that bai ($LASTEXITCODE)." }
} finally {
    Pop-Location
}
