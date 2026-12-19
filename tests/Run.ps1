param([string]$Build=(Join-Path $PSScriptRoot "../.qa/native"))
ctest --test-dir $Build --output-on-failure --no-tests=error
if($LASTEXITCODE){throw "Native tests failed"}
