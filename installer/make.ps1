# Builds "Install nocat menu.cmd" and the two files the GitHub release needs beside it.
#   powershell -ExecutionPolicy Bypass -File make.ps1 -Pack ..\keepstate\pack-r9-1229 -Version 0.4 -Tag v0.4 -Number 1
# -Pack    folder with nocat.asi, ViceHook.dll, nocat and licenses in it (a mods folder without anybody's settings)
# -Number  goes up by one with every menu that is published: installers never go back to a lower one
# -Tag     the release these files are put in. -Loader: ViceHook's signed xinput1_4.dll
# -Keys    folder with nocat-update.key and nocat-update.public.xml
# -InstallerOnly  only the cmd, with the hashes in pins.json and the public key: the private key is not used
# Out: release\Install nocat menu.cmd, release\nocat-menu.zip, release\nocat-menu.txt. Nothing is uploaded.
param([switch]$InstallerOnly, [Parameter(Mandatory)][string]$Pack, [Parameter(Mandatory)][string]$Version, [Parameter(Mandatory)][string]$Tag, [Parameter(Mandatory)][int]$Number, [string]$Keys, [string]$Out, [string]$Loader, [string]$Script, [string]$Pins)
$ErrorActionPreference = 'Stop'; $Utf8 = New-Object Text.UTF8Encoding($false); $Here = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not $Keys) { $Keys = Join-Path $Here '..\keys' }; if (-not $Out) { $Out = Join-Path $Here 'release' }; if (-not $Loader) { $Loader = Join-Path $Here 'xinput1_4.dll' }; if (-not $Script) { $Script = Join-Path $Here 'menu.ps1' }
Add-Type -AssemblyName System.Security, System.IO.Compression, System.IO.Compression.FileSystem
$pub = [IO.File]::ReadAllText((Join-Path $Keys 'nocat-update.public.xml')); $Pack = (Resolve-Path -LiteralPath $Pack).ProviderPath.TrimEnd('\')
function Get-Sha([byte[]]$b) { $h = [Security.Cryptography.SHA256]::Create(); try { return ([BitConverter]::ToString($h.ComputeHash($b)) -replace '-').ToLower() } finally { $h.Dispose() } }
if (-not $Pins) { $Pins = Join-Path $Here 'pins.json' }
foreach ($f in 'nocat.asi', 'ViceHook.dll', 'nocat', 'licenses') { if (-not (Test-Path -LiteralPath (Join-Path $Pack $f))) { throw "$f is missing in $Pack" } }
if ($Version -notmatch '^[A-Za-z0-9._-]+$' -or $Tag -notmatch '^[A-Za-z0-9._-]+$') { throw 'Version and Tag: letters, numbers, dots.' }
if ((Get-AuthenticodeSignature -LiteralPath (Join-Path $Pack 'ViceHook.dll')).Status -ne 'Valid') { Write-Warning 'ViceHook.dll is not signed, or changed.' }
[void](New-Item -ItemType Directory -Force -Path $Out); $list = Join-Path $Out 'nocat-menu.txt'
if (Test-Path -LiteralPath $list) { $t = [IO.File]::ReadAllText($list); $o = $t.Substring($t.IndexOf("`n") + 1) | ConvertFrom-Json; if ($o.build -gt $Number) { throw "Number $($o.build) was made already, $Number is older." } }

# 1. The menu zip: the pack and the loader, nothing else. Somebody's own settings must not travel along.
$files = @(Get-ChildItem -LiteralPath $Pack -Recurse -File -Force | ForEach-Object { $_.FullName.Substring($Pack.Length + 1).Replace('\', '/') })
$bad = @($files | Where-Object { $_ -notmatch '^(nocat\.asi|ViceHook\.dll|nocat/.+|licenses/.+)$' -or $_ -match '(settings\.ini|\.log|\.key|password[^/]*)$' }); if ($bad.Count) { throw "Not meant for others: $($bad -join ', ')" }
[Array]::Sort($files, [StringComparer]::Ordinal); $tree = ''; $m = New-Object IO.MemoryStream; $z = New-Object IO.Compression.ZipArchive($m, [IO.Compression.ZipArchiveMode]::Create, $true)
$add = { param($n, [byte[]]$b) $e = $z.CreateEntry($n, [IO.Compression.CompressionLevel]::Optimal); $e.LastWriteTime = [DateTimeOffset]'2026-01-01'; $s = $e.Open(); $s.Write($b, 0, $b.Length); $s.Dispose() }
foreach ($f in $files) { $b = [IO.File]::ReadAllBytes((Join-Path $Pack $f)); $tree += "$f $(Get-Sha $b)`n"; & $add "mods/$f" $b }
$lb = [IO.File]::ReadAllBytes($Loader); & $add 'bin/xinput1_4.dll' $lb; $z.Dispose(); $zip = $m.ToArray()

if (-not $InstallerOnly) {
# 2. The list and its signature over exactly these bytes
$all = [ordered]@{ product = 'nocat-menu'; format = 1; build = $Number; version = $Version; game = [ordered]@{ name = '1.0.2.1'; stamp = 1794606036 }; tree = (Get-Sha ($Utf8.GetBytes($tree))); loader = (Get-Sha $lb); zip = [ordered]@{ name = 'nocat-menu.zip'; tag = $Tag; sha256 = (Get-Sha $zip); size = $zip.Length } }
$bytes = $Utf8.GetBytes((ConvertTo-Json -InputObject $all -Depth 4 -Compress))
$secret = [Security.Cryptography.ProtectedData]::Unprotect([IO.File]::ReadAllBytes((Join-Path $Keys 'nocat-update.key')), $null, 'CurrentUser')
$r = New-Object Security.Cryptography.RSACryptoServiceProvider; $r.PersistKeyInCsp = $false; $r.FromXmlString([Text.Encoding]::UTF8.GetString($secret)); [Array]::Clear($secret, 0, $secret.Length); $sig = $r.SignData($bytes, 'SHA256'); $r.Clear()
$v = New-Object Security.Cryptography.RSACryptoServiceProvider; $v.PersistKeyInCsp = $false; $v.FromXmlString($pub); if (-not $v.VerifyData($bytes, 'SHA256', $sig)) { throw 'The public key does not fit the private one.' }
$signed = $Utf8.GetBytes([Convert]::ToBase64String($sig) + "`n" + $Utf8.GetString($bytes))
}

# 3. The installer, with the list inside for people without GitHub
$ps = [IO.File]::ReadAllText($Script).Replace("`r`n", "`n"); if ($ps -match '[^\x00-\x7F]') { throw 'menu.ps1 has a character outside plain ASCII in it.' }
$err = $null; [void][Management.Automation.Language.Parser]::ParseInput($ps, [ref]$null, [ref]$err); if ($err.Count) { throw "menu.ps1, line $($err[0].Extent.StartLineNumber): $($err[0].Message)" }
$t = [IO.File]::ReadAllText((Join-Path $Here 'head.cmd')).Replace("`r`n", "`n"); $in = [ordered]@{}
foreach ($f in 'Barlow-Medium.ttf', 'Barlow-SemiBold.ttf', 'OFL-Barlow.txt', 'nocat.ico') { $in[$f] = [IO.File]::ReadAllBytes((Join-Path $Here "look\$f")) }
$in['xinput1_4.dll'] = $lb; $in['ViceHook.dll'] = [IO.File]::ReadAllBytes((Join-Path $Pack 'ViceHook.dll')); $in['pins.json'] = [IO.File]::ReadAllBytes($Pins); if ($signed) { $in['nocat-menu.txt'] = $signed }
foreach ($f in $in.Keys) { $t += "#FILE $f`n" + ([Convert]::ToBase64String($in[$f], 'InsertLineBreaks') -replace "`r") + "`n#END`n" }
$cmd = $Utf8.GetBytes(($t + '#PS' + "START`n" + $ps.Replace('@BUILD@', "$Number").Replace('@PUBKEY@', $pub)).Replace("`n", "`r`n"))
$try = Join-Path ([IO.Path]::GetTempPath()) "nocat-menu-selftest-$PID.cmd"; [IO.File]::WriteAllBytes($try, $cmd); $env:NM_SELFTEST = '1'; $env:NM_QUIET = '1'
try { $said = & $env:ComSpec /d /c $try | Out-String } finally { Remove-Item -LiteralPath $try -Force; Remove-Item env:NM_SELFTEST, env:NM_QUIET }
if ($said -notmatch 'selftest ok') { throw "The installer does not open, so nothing was made: $said" }
if ($signed) { [IO.File]::WriteAllBytes((Join-Path $Out 'nocat-menu.zip'), $zip); [IO.File]::WriteAllBytes($list, $signed) }; [IO.File]::WriteAllBytes((Join-Path $Out 'Install nocat menu.cmd'), $cmd)
Write-Host ('Menu {0}, number {1}: {2} files, zip {3:N1} MB, installer {4:N0} KB, in {5}' -f $Version, $Number, $files.Count, ($zip.Length / 1MB), ($cmd.Length / 1KB), $Out)
