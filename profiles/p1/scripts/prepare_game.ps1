param(
    [Parameter(Mandatory = $true)]
    [string]$IsoPath,
    [string]$PspDecryptPath = "",
    [switch]$ExtractUsrdir
)

$ErrorActionPreference = "Stop"
$RepoRoot = Resolve-Path (Join-Path $PSScriptRoot "..\..\..")
$PrepScript = Join-Path $RepoRoot "profiles\p2_common\tools\prepare_p2_iso.py"

$pyArgs = @($PrepScript, "--profile", "p1", "--iso", $IsoPath)
if ($PspDecryptPath) { $pyArgs += @("--pspdecrypt", $PspDecryptPath) }
if ($ExtractUsrdir) { $pyArgs += "--extract-usrdir" }

& python @pyArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
