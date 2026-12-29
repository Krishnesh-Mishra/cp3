param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]] $SuiteArgs
)
python (Join-Path $PSScriptRoot "run_benchmark.py") @SuiteArgs
exit $LASTEXITCODE
