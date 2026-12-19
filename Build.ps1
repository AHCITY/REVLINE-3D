param([switch]$Package,[int]$Jobs=3)
$ErrorActionPreference="Stop"
$build=Join-Path $PSScriptRoot ".qa/native"
cmake -S $PSScriptRoot -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
if($LASTEXITCODE){throw "CMake configuration failed"}
cmake --build $build --parallel $Jobs
if($LASTEXITCODE){throw "Native build failed"}
ctest --test-dir $build --output-on-failure
if($LASTEXITCODE){throw "Verification failed"}
if($Package){
    cmake --build $build --target portable
    if($LASTEXITCODE){throw "Packaging failed"}
}
