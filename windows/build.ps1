# Builds "DNA Matrix.scr" with the C# compiler that ships with Windows
# (.NET Framework 4). Nothing to install except Python, which regenerates
# the motif and theme table from dna_motifs.h / dna_themes.h.
#
#   .\windows\build.ps1            # build windows\DNA Matrix.scr
#   .\windows\build.ps1 install    # build, copy to %LOCALAPPDATA%, open Screen Saver Settings

param([string]$Action = "build")
$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path

$py = Get-Command python -ErrorAction SilentlyContinue
if ($py) {
    & python -I (Join-Path $here "gen_motifs.py")
    if ($LASTEXITCODE -ne 0) { throw "gen_motifs.py failed" }
} else {
    Write-Warning "python not found: using the checked-in Motifs.cs"
}

$csc = Join-Path $env:WINDIR "Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if (-not (Test-Path $csc)) { $csc = Join-Path $env:WINDIR "Microsoft.NET\Framework\v4.0.30319\csc.exe" }
if (-not (Test-Path $csc)) { throw "csc.exe from .NET Framework 4 not found" }

$out = Join-Path $here "DNA Matrix.scr"
& $csc /nologo /target:winexe /optimize+ /codepage:65001 "/out:$out" `
    /r:System.Windows.Forms.dll /r:System.Drawing.dll `
    (Join-Path $here "DNAMatrix.cs") (Join-Path $here "Motifs.cs")
if ($LASTEXITCODE -ne 0) { throw "compile failed" }
Write-Host "built $out"

if ($Action -eq "install") {
    # Use the built file where it is, so one antivirus exception for this
    # folder covers both building and running it.
    $scr = $out
    # Point Windows at it, the same as picking it in Screen Saver Settings.
    Set-ItemProperty "HKCU:\Control Panel\Desktop" -Name "SCRNSAVE.EXE" -Value $scr
    Set-ItemProperty "HKCU:\Control Panel\Desktop" -Name "ScreenSaveActive" -Value "1"
    Write-Host "installed $scr"
    Start-Process control.exe -ArgumentList "desk.cpl,,@screensaver"
}
