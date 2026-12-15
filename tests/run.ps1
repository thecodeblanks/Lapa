$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
$testOutput = Join-Path $env:TEMP 'lapa_tests'
New-Item -ItemType Directory -Force -Path $testOutput | Out-Null
$vcvars = 'C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat'
$env:PATH = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer;' + $env:PATH
# The compiler's temporary files stay in the task's own temp directory. No cleanup removes files.
$command = 'call "{0}" >nul && cl /nologo /std:c++20 /EHsc /O2 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"{1}\lapa_native" "{1}\tests\sim_tests.cpp" "{1}\lapa_native\sim.cpp" "{1}\lapa_native\people.cpp" "{1}\lapa_native\village.cpp" "{1}\lapa_native\crossing.cpp" /Fe:"{2}\sim_tests.exe" /link user32.lib' -f $vcvars,$taskRoot,$testOutput
Push-Location $testOutput
try {
    & cmd.exe /d /s /c $command
    if ($LASTEXITCODE -ne 0) { throw 'Test compilation failed' }
    & (Join-Path $testOutput 'sim_tests.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Simulation test failed' }
} finally { Pop-Location }

foreach ($culture in @('tr-TR', 'en-US')) {
    & dotnet run --project (Join-Path $PSScriptRoot 'SettingsTests\SettingsTests.csproj') --configuration Release -- $culture
    if ($LASTEXITCODE -ne 0) { throw "Settings tests failed ($culture)" }
}
