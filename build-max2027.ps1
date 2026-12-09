param([Parameter(Mandatory=$true)][string]$MaxSdkRoot)
$ErrorActionPreference='Stop'
cmake -S $PSScriptRoot -B "$PSScriptRoot/build-max2027" -G "Visual Studio 17 2022" -A x64 -DBUILD_MAX_PLUGIN=ON "-DMAXSDK_ROOT=$MaxSdkRoot"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
cmake --build "$PSScriptRoot/build-max2027" --config Release
if ($LASTEXITCODE) { exit $LASTEXITCODE }
ctest --test-dir "$PSScriptRoot/build-max2027" -C Release --output-on-failure
exit $LASTEXITCODE
