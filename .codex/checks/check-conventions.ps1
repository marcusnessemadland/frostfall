param(
	[string]$Root = (Join-Path $PSScriptRoot '../..'),
	[switch]$Strict
)
$ErrorActionPreference = 'Stop'
$arguments = @((Join-Path $PSScriptRoot 'check-conventions.py'), '--root', $Root)
if ($Strict) { $arguments += '--strict' }
& python @arguments
exit $LASTEXITCODE
