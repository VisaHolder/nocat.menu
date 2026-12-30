# Puts the single player mod menu nocat.menu into a GTA VI launcher on this PC, updates it, and takes it out again.
# It only touches the mods folder of the launcher you pick (and the few files named below), after making a copy of it in 'nocat backup' beside it.
# No admin rights, nothing is closed by force, no launcher or game is ever downloaded.
$ErrorActionPreference = 'Stop'; $ProgressPreference = 'SilentlyContinue'
$Build = [int]'@BUILD@'
$PublicKey = '@PUBKEY@'      # only a menu signed with the key that belongs to this one is ever installed
$Web = 'https://github.com/VisaHolder/nocat.menu/releases'
if ($env:NM_WEB) { $Web = $env:NM_WEB }
$Loc = $env:LOCALAPPDATA; $App = $env:APPDATA
$Store = Join-Path $Loc 'nocat menu'      # the menu as it was downloaded, and the log
$Quiet = [bool]$env:NM_QUIET
$Utf8 = New-Object Text.UTF8Encoding($false)
$Games = 'larp', 'larp-znver5', 'larp-alderlake', 'larp-launcher', 'vodka', 'vodka-launcher', 'vodka-continued', 'vodka-continued-launcher', 'tequila', 'tequila-launcher', 'MiniXS', 'darner', 'victory', 'victory-amd', 'victory-nvidia', 'victory-intel', 'foxhound', 'OceanDrive', 'Nerr', 'Shadder', 'coroq-engine', 'game_scarlett_master'

# ---- what you see: the window, or without one the console ----
function Write-Log($t) { try { [void][IO.Directory]::CreateDirectory($Store); [IO.File]::AppendAllText((Join-Path $Store 'install.log'), ('{0:yyyy-MM-dd HH:mm:ss} {1}' -f (Get-Date), $t) + "`r`n", $Utf8) } catch { } }
function Tell($line, $note) {
    if ($S) { $S.Line = $line; $S.Note = "$note"; $S.Detail = '' } else { Write-Host $line; if ($note) { Write-Host "   $note" } }
    Write-Log "$line $note"
}
function Set-Range($from, $to) { $script:From = $from; $script:To = $to; if ($S) { $S.Percent = $from; $S.Detail = '' } }
function Set-Part($done, $total, $detail) { if ($S -and $total -gt 0) { $S.Percent = $script:From + ($script:To - $script:From) * [Math]::Min(1, $done / $total); $S.Detail = "$detail" } }
function Stop-Here($text) { throw "STOP:$text" }
function Wait-Answer($q) { $S.Answer = $null; $S.Ask = $q; [void]$S.Got.WaitOne(); return $S.Answer }
function Ask-Pick($line, $note, $choices) {
    # choices: text, answer, text, answer... The first one is what Enter does.
    Write-Log "asks: $line | $note"
    if ($Quiet) {
        # for tests: NM_SAY holds the answers it may give, the first one that fits is taken
        Write-Host "ASK $line | $note"; foreach ($x in "$env:NM_SAY".Split(',')) { for ($i = 1; $i -lt $choices.Count; $i += 2) { if ("$($choices[$i])" -eq $x) { return $x } } }; if ($choices -contains 'back') { return 'back' }; return $choices[$choices.Count - 1]
    }
    if ($S) { $a = Wait-Answer @{ kind = 'pick'; line = $line; note = "$note"; choices = $choices }; Write-Log "answer: $a"; return $a }
    Write-Host ''; Write-Host $line; if ($note) { Write-Host $note }
    for ($i = 0; $i -lt $choices.Count; $i += 2) { Write-Host ('   {0}  {1}' -f ($i / 2 + 1), $choices[$i]) }
    while ($true) { $n = Read-Host 'Type a number'; if (-not $n) { $n = '1' }; if ($n -match '^\d$' -and [int]$n -ge 1 -and [int]$n -le $choices.Count / 2) { return $choices[2 * [int]$n - 1] } }
}
function Ask-Launcher($rows) {
    # rows: head (only a title), t (name), s (folder), g (what is in it), ok (what the button says), out (it can be taken out). Answer: 'go 2', 'out 2' or 'folder'.
    $line = 'Where should the menu go?'; $note = 'Pick your launcher.'
    if ($S) { return (Wait-Answer @{ kind = 'list'; line = $line; note = $note; items = @($rows) }) }
    Write-Host ''; Write-Host $line; $n = 0
    foreach ($r in $rows) { if ($r.head) { Write-Host "   $($r.t)" } else { Write-Host ('   {0}  {1}{2}' -f $n, $r.t, $(if ($r.g) { "  ($($r.g))" })); Write-Host "        $($r.s)" }; $n++ }
    while ($true) {
        $a = Read-Host 'Type a number to install, r and the number to remove, or f for another folder'
        if ($a -eq 'f') { return 'folder' }
        if ($a -match '^(r?)\s*(\d+)$' -and [int]$Matches[2] -lt $rows.Count -and -not $rows[[int]$Matches[2]].head) { return $(if ($Matches[1]) { 'out ' } else { 'go ' }) + $Matches[2] }
    }
}
function Pick-Folder($text) {
    if (-not $S) { Write-Host ''; Write-Host $text; return (Read-Host 'Type or paste the folder').Trim('" ') }
    Tell $text 'A window to choose the folder is open.'
    Add-Type -AssemblyName System.Windows.Forms
    $d = New-Object System.Windows.Forms.FolderBrowserDialog; $d.Description = $text; $d.ShowNewFolderButton = $false
    $o = New-Object System.Windows.Forms.Form; $o.TopMost = $true
    if ($d.ShowDialog($o) -eq 'OK') { return $d.SelectedPath }
    return $null
}

# ---- files ----
function Test-File($p) { return [bool]("$p" -and [IO.File]::Exists($p)) }
function Test-Dir($p) { return [bool]("$p" -and [IO.Directory]::Exists($p)) }
function Join($a, $b) { if (-not "$a") { return '' }; if ("$a" -match '^[A-Za-z]:$') { $a = "$a\" }; try { return [IO.Path]::GetFullPath([IO.Path]::Combine("$a", $b)) } catch { return '' } }   # Join-Path breaks on a drive that is not there
function Read-Json($p) { if (Test-File $p) { try { return ([IO.File]::ReadAllText($p) | ConvertFrom-Json) } catch { } }; return $null }
function Get-Sha($path) { $h = [Security.Cryptography.SHA256]::Create(); $f = [IO.File]::Open($path, 'Open', 'Read', 'ReadWrite'); try { return ([BitConverter]::ToString($h.ComputeHash($f)) -replace '-').ToLower() } finally { $f.Dispose(); $h.Dispose() } }
function Get-TextSha($t) { $h = [Security.Cryptography.SHA256]::Create(); try { return ([BitConverter]::ToString($h.ComputeHash($Utf8.GetBytes($t))) -replace '-').ToLower() } finally { $h.Dispose() } }
function Set-Plain($p) { $a = [IO.File]::GetAttributes($p); if ($a -band [IO.FileAttributes]::ReadOnly) { [IO.File]::SetAttributes($p, ($a -band (-bnot [IO.FileAttributes]::ReadOnly))) } }
function Copy-File($from, $to) { [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to)); if ([IO.File]::Exists($to)) { Set-Plain $to }; [IO.File]::Copy($from, $to, $true); Set-Plain $to }
function Get-Inner($dir) {
    # Every file below a folder. Links to other places are left alone.
    $all = New-Object Collections.ArrayList; $todo = New-Object Collections.Stack; $todo.Push($dir)
    while ($todo.Count) {
        $d = $todo.Pop(); foreach ($f in [IO.Directory]::GetFiles($d)) { [void]$all.Add($f) }
        foreach ($x in [IO.Directory]::GetDirectories($d)) { if (-not ([IO.File]::GetAttributes($x) -band [IO.FileAttributes]::ReparsePoint)) { $todo.Push($x) } }
    }
    return $all.ToArray()
}
function Copy-Dir($from, $to) { [void][IO.Directory]::CreateDirectory($to); foreach ($f in (Get-Inner $from)) { Copy-File $f (Join-Path $to $f.Substring($from.Length + 1)) } }
function Remove-Dir($dir) { if (Test-Dir $dir) { foreach ($f in (Get-Inner $dir)) { Set-Plain $f }; [IO.Directory]::Delete($dir, $true) } }
function Test-Has($path, $word) {
    # Is this word somewhere in the program? Read in pieces, some are large.
    $l = [Text.Encoding]::GetEncoding(28591); $f = [IO.File]::Open($path, 'Open', 'Read', 'ReadWrite'); $b = New-Object byte[] 4194304; $tail = ''
    try { while (($n = $f.Read($b, 0, $b.Length)) -gt 0) { $t = $tail + $l.GetString($b, 0, $n); if ($t.IndexOf($word, [StringComparison]::Ordinal) -ge 0) { return $true }; $tail = $t.Substring([Math]::Max(0, $t.Length - $word.Length)) } } finally { $f.Dispose() }
    return $false
}
function Get-Inside($name) {
    # A small file that travels inside this one.
    $all = [IO.File]::ReadAllText($env:NC_SELF); $i = $all.IndexOf('#FI' + "LE $name", [StringComparison]::Ordinal); if ($i -lt 0) { return $null }
    $i = $all.IndexOf("`n", $i); $j = $all.IndexOf('#EN' + 'D', $i, [StringComparison]::Ordinal)
    return , [Convert]::FromBase64String($all.Substring($i, $j - $i))
}

# ---- the menu itself: the newest from GitHub, or a zip beside this file ----
function Read-List([byte[]]$b) {
    # First line: the signature. The rest: the list it signs, to the byte.
    try {
        $i = [Array]::IndexOf($b, [byte]10); if ($i -lt 1) { return $null }; $sig = [Convert]::FromBase64String([Text.Encoding]::ASCII.GetString($b, 0, $i).Trim())
        $body = New-Object byte[] ($b.Length - $i - 1); [Array]::Copy($b, $i + 1, $body, 0, $body.Length)
        $r = New-Object Security.Cryptography.RSACryptoServiceProvider; $r.PersistKeyInCsp = $false; $r.FromXmlString($PublicKey)
        $ok = $r.VerifyData($body, 'SHA256', $sig); $r.Clear()
        if (-not $ok) { return $null }
        $l = [Text.Encoding]::UTF8.GetString($body) | ConvertFrom-Json
    } catch { return $null }
    return (Test-List $l)
}
function Test-List($l) {
    if ($l.product -ne 'nocat-menu' -or $l.format -ne 1 -or $l.build -isnot [int] -or $l.tree -notmatch '^[0-9a-f]{64}$' -or $l.loader -notmatch '^[0-9a-f]{64}$') { return $null }
    if ($l.zip -and ($l.zip.sha256 -notmatch '^[0-9a-f]{64}$' -or $l.zip.name -notmatch '^[A-Za-z0-9._-]+\.zip$' -or $l.zip.tag -notmatch '^[A-Za-z0-9._-]+$' -or $l.zip.size -le 0 -or $l.zip.size -gt 300MB)) { return $null }
    return $l
}
function Get-Web($url, $to, $max, $total) {
    # A file from the internet. $null: it is not there. An error: no connection.
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $a = $null; $o = $null
    try {
        $r = [Net.HttpWebRequest]::Create($url); $r.UserAgent = 'nocat-menu-installer'; $r.Timeout = 12000; $r.ReadWriteTimeout = 15000; $r.CachePolicy = New-Object Net.Cache.RequestCachePolicy('NoCacheNoStore')
        try { $a = $r.GetResponse() } catch [Net.WebException] { if ($_.Exception.Response -and [int]$_.Exception.Response.StatusCode -eq 404) { return $false }; throw }
        $in = $a.GetResponseStream(); $o = $(if ($to) { [IO.File]::Create($to) } else { New-Object IO.MemoryStream }); $b = New-Object byte[] 131072; $done = 0
        while (($n = $in.Read($b, 0, $b.Length)) -gt 0) {
            $done += $n; if ($done -gt $max) { throw 'too much' }
            $o.Write($b, 0, $n); if ($total) { Set-Part $done $total ('{0:N1} of {1:N1} MB' -f ($done / 1MB), ($total / 1MB)) }
        }
        if ($to) { return $true }; return , $o.ToArray()
    } finally { if ($o) { $o.Dispose() }; if ($a) { $a.Close() } }
}
function Open-Pack($zip) {
    # Unpacks a menu zip in our own folder and says what is in it. Nothing of it is used before the signature fits.
    $dir = Join-Path $Store ('new-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)); Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    $z = $null
    try {
        $z = [IO.Compression.ZipFile]::OpenRead($zip); $top = $null; $inner = $null; $n = 0; $size = 0L
        foreach ($e in $z.Entries) { if ($e.FullName -match '^([^/\\:]+/)?mods/nocat\.asi$') { $top = "$($Matches[1])" } }
        if ($null -eq $top) { return $null }
        foreach ($e in $z.Entries) {
            if (-not $e.Name -or -not $e.FullName.StartsWith($top, [StringComparison]::Ordinal)) { continue }
            $p = $e.FullName.Substring($top.Length); if ($p.StartsWith('licenses/', [StringComparison]::Ordinal)) { $p = "mods/$p" }; if ($p -cne 'nocat-menu.txt' -and $p -cne 'bin/xinput1_4.dll' -and -not $p.StartsWith('mods/', [StringComparison]::Ordinal)) { continue }
            if ($p -match '(^|/)\.\.?(/|$)|[\\:*?"<>|\x00-\x1f]|[. ](/|$)|//') { return $null }
            $n++; $size += $e.Length; if ($n -gt 5000 -or $size -gt 600MB) { return $null }
            $to = Join-Path $dir $p.Replace('/', '\'); [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to)); [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $to, $true)
        }
        $i = Join-Path $dir 'nocat-menu.txt'; if (Test-File $i) { $inner = Read-List ([IO.File]::ReadAllBytes($i)) }
        $m = Join-Path $dir 'mods'; $vh = Join-Path $m 'ViceHook.dll'; if (-not (Test-File $vh)) { [IO.File]::WriteAllBytes($vh, (Get-Inside 'ViceHook.dll')) }; $l = Join-Path $dir 'bin\xinput1_4.dll'
        return @{ dir = $dir; tree = (Get-Tree $m); loader = $(if (Test-File $l) { Get-Sha $l }); inner = $inner }
    } catch { Write-Log "not a menu zip: $zip $($_.Exception.Message)"; return $null } finally { if ($z) { $z.Dispose() } }
}
function Get-Tree($m) {
    # One number for all files in the mods folder of a pack: their names and what is in them.
    $l = New-Object Collections.Generic.List[string]; foreach ($f in (Get-Inner $m)) { $l.Add($f.Substring($m.Length + 1).Replace('\', '/') + ' ' + (Get-Sha $f)) }
    $a = $l.ToArray(); [Array]::Sort($a, [StringComparer]::Ordinal); return (Get-TextSha (($a -join "`n") + "`n"))
}
function Find-News {
    # The signed list of the newest menu. Without internet: the newest list we have here.
    $script:Lists = @(); $script:Offline = ''
    $raw = New-Object Collections.ArrayList; [void]$raw.Add((Get-Inside 'nocat-menu.txt'))
    foreach ($f in (Join $Store 'nocat-menu.txt'), (Join ([IO.Path]::GetDirectoryName($env:NC_SELF)) 'nocat-menu.txt')) { if (Test-File $f) { [void]$raw.Add([IO.File]::ReadAllBytes($f)) } }
    foreach ($b in $raw) { if ($b) { $l = Read-List $b; if ($l) { $script:Lists += $l } } }
    # The menus this file knows by their hash from the day it was made: no signature needed, they are part of this file
    foreach ($l in @([Text.Encoding]::UTF8.GetString((Get-Inside 'pins.json')) | ConvertFrom-Json | ForEach-Object { $_ })) { $l = Test-List $l; if ($l) { $script:Lists += $l } }
    try {
        $w = Get-Web "$Web/latest/download/nocat-menu.txt" $null 1MB
        if ($w -is [bool]) { Write-Log 'no signed list in the newest release: the menu this file knows is used' }
        else {
            $l = Read-List $w; if (-not $l -or -not $l.zip) { $script:Offline = 'What GitHub sent is not signed by nocat, so it was not used.' }
            else { $l | Add-Member -NotePropertyName web -NotePropertyValue $true; $top = ($script:Lists | Measure-Object -Property build -Maximum).Maximum; $script:Lists += $l; if ($l.build -ge $top) { [void][IO.Directory]::CreateDirectory($Store); [IO.File]::WriteAllBytes((Join-Path $Store 'nocat-menu.txt'), $w) } }
        }
    } catch { $script:Offline = 'GitHub could not be reached.' }
    if ($script:Offline) { Write-Log $script:Offline }
    $script:Lists = @($script:Lists | Sort-Object { $_.build }, { [int][bool]$_.web }, { [int](-not $_.zip) } -Descending)
}
function Get-Pack {
    # The newest menu that can be had, unpacked and checked.
    if ($script:Pack) { return $script:Pack }
    $here = [IO.Path]::GetDirectoryName($env:NC_SELF); $opened = @{}
    $zips = @(foreach ($d in $Store, $here) { if (Test-Dir $d) { [IO.Directory]::GetFiles($d, '*.zip') | Where-Object { [IO.Path]::GetFileName($_) -match '^nocat.*menu.*\.zip$' } } })
    $open = { param($z) if (-not $opened.ContainsKey($z)) { $opened[$z] = Open-Pack $z; if ($opened[$z].inner) { $script:Lists = @($script:Lists + $opened[$z].inner | Sort-Object { $_.build } -Descending) } }; return $opened[$z] }
    if ($zips.Count) { Tell 'Looking at the menu on this PC' $script:Offline; foreach ($z in $zips) { [void](& $open $z) } }
    foreach ($l in @($script:Lists)) {
        foreach ($z in $zips) { $p = & $open $z; if ($p -and $p.tree -eq $l.tree -and (-not $p.loader -or $p.loader -eq $l.loader)) { $script:Pack = @{ dir = $p.dir; list = $l; loader = [bool]$p.loader }; break } }
        if ($script:Pack) { break }
        if ($l.zip) {
            Tell "Getting the menu $($l.version)" 'It comes from GitHub and is checked before anything is changed.'
            $to = Join-Path $Store 'nocat-menu.zip'; [void][IO.Directory]::CreateDirectory($Store); $tmp = "$to.part"
            foreach ($try in 1, 2) {
                try {
                    $script:Offline = 'The menu could not be fetched from GitHub.'
                    $ok = Get-Web "$Web/download/$($l.zip.tag)/$($l.zip.name)" $tmp ($l.zip.size) ($l.zip.size)
                    if (-not $ok) { Write-Log 'the zip is not in the release'; break }
                    if ((Get-Sha $tmp) -eq $l.zip.sha256) {
                        if (Test-File $to) { [IO.File]::Delete($to) }; [IO.File]::Move($tmp, $to); $p = Open-Pack $to
                        if ($p -and $p.tree -eq $l.tree -and (-not $p.loader -or $p.loader -eq $l.loader)) { $script:Pack = @{ dir = $p.dir; list = $l; loader = [bool]$p.loader }; $script:Offline = '' }; break
                    }
                    Write-Log 'the download is not the file it should be'; $script:Offline = 'The download was not the file it should be, so it was deleted.'
                } catch { Write-Log "download: $($_.Exception.Message)"; $script:Offline = 'The menu could not be fetched from GitHub.' }
            }
            if (Test-File $tmp) { [IO.File]::Delete($tmp) }
            if ($script:Pack) { break }
        }
    }
    foreach ($o in $opened.Values) { if ($o -and $o.dir -ne $script:Pack.dir) { try { Remove-Dir $o.dir } catch { } } }
    if (-not $script:Pack) {
        $bad = @($opened.Values | Where-Object { $_ }).Count
        Stop-Here "$($script:Offline) $(if ($bad) { 'The zip beside this file is not one signed by nocat, or it was changed, so it was not used.' } else { 'You can also put the file nocat-menu.zip in the same folder as this one, then try again.' }) Nothing on your PC was changed."
    }
    Write-Log "menu $($script:Pack.list.version), build $($script:Pack.list.build)"; return $script:Pack
}

# ---- the launchers on this PC ----
$Keys = @{ darner = 'F6'; victory = 'F7'; revictory = 'F7'; foxhound = 'F7' }
function Get-Ver($p) { if (Test-File $p) { try { $v = [Diagnostics.FileVersionInfo]::GetVersionInfo($p).FileVersion; if ("$v" -match '^\s*(\d+(\.\d+)+)') { return ($Matches[1] -replace '(\.0)$', '') } } catch { } }; return '' }
function New-Spot($kind, $name, $root, $exe, $mods, $ver, $ok, $hint) {
    # ok: 'yes' (we ran it), 'maybe' (should work, not tried by us), 'no' (cannot work). mods: the folders this launcher reads, the first one first.
    $mods = @($mods | Where-Object { $_ }); $m = $mods | Select-Object -First 1
    foreach ($f in 'ViceHook.dll', 'nocat.asi') { foreach ($x in $mods) { if (Test-File (Join $x $f)) { $m = $x; break } } }
    $v = "$ver" -replace '^[vV](?=\d)', ''; if ($v -notmatch '^[A-Za-z0-9 ._+-]{1,24}$') { $v = '' }
    return [pscustomobject]@{ kind = $kind; name = $name; root = "$root".TrimEnd('\'); exe = $exe; mods = $m; ver = $v; ok = $ok; hint = $hint; native = $false; loader = ''; has = (Test-File (Join $m 'nocat.asi')) }
}
function Test-Loads($exe) { return ((Test-Has $exe 'LARP_MODS_DIR') -or (Test-Has $exe 'LARP_PLUGIN_HOST')) }
function Get-Spot($root, $name, $ver) {
    # Which launcher is in this folder? $null: none that we know.
    if (-not (Test-Dir $root)) { return $null }
    $root = [IO.Path]::GetFullPath($root).TrimEnd('\'); $has = { param($f) Test-File (Join $root $f) }
    $lmb = (& $has 'lmb.toml') -or (& $has 'larp_runtime.dll')
    if (-not $lmb -and (& $has 'larp-launcher.exe')) { $lmb = "$([Diagnostics.FileVersionInfo]::GetVersionInfo((Join $root 'larp-launcher.exe')).ProductName)" -match 'more better' }
    if ($lmb) {
        $native = (& $has 'larp_runtime.dll') -or ((& $has 'larp.exe') -and -not (& $has 'bin\larp.exe'))
        if (-not $ver) { $t = Join $root 'installed-version.txt'; $ver = $(if (Test-File $t) { [IO.File]::ReadAllText($t).Trim() } else { Get-Ver (Join $root 'larp-launcher.exe') }) }
        $mods = @((Join $root 'mods')); if (-not $native) { $mods += (Join $root 'bin\mods') }
        $one = New-Spot 'lmb' $(if ($name) { $name } else { 'Larp More Better' }) $root (Join $root $(if ($native) { 'larp.exe' } else { 'bin\larp.exe' })) $mods $ver $(if ($native) { 'maybe' } else { 'yes' }) ''
        $one.native = $native; return $one
    }
    foreach ($x in @('vodka-continued.exe', 'vodka-continued', 'Vodka Continued', 'maybe', 'If the menu does not open: on the Mods page of the launcher, Native mods has to be on.'),
        @('tequila.exe', 'tequila', 'Tequila', 'yes', ''), @('vodka.exe', 'vodka', 'VODKA', 'yes', ''),
        @('victory-amd.exe', 'bogdy', "Bogdy's VIctory", 'maybe', 'Switch off the menu this launcher brings itself.'), @('victory-nvidia.exe', 'bogdy', "Bogdy's VIctory", 'maybe', 'Switch off the menu this launcher brings itself.'), @('victory-intel.exe', 'bogdy', "Bogdy's VIctory", 'maybe', 'Switch off the menu this launcher brings itself.')) {
        $at = @('', 'bin\', 'target\release\') | Where-Object { & $has "$_$($x[0])" } | Select-Object -First 1
        if ($null -eq $at) { continue }
        $exe = Join $root "$at$($x[0])"; $dir = [IO.Path]::GetDirectoryName($exe)
        $one = New-Spot $x[1] $(if ($name) { $name } else { $x[2] }) $root $exe (Join $dir 'mods') $(if ($ver) { $ver } else { Get-Ver $exe }) $x[3] $x[4]
        if ($x[1] -ne 'bogdy') { $one.loader = Join $dir 'xinput1_4.dll' }
        return $one
    }
    if ((& $has 'Shadder.exe') -or (& $has 'shadder-v10-engine.exe')) { return (New-Spot 'shadder' 'SHADDER' $root '' (Join $root 'engine\mods') $ver 'no' 'SHADDER empties its mods folder at every start, so the menu would be gone again.') }
    if ((& $has 'coroq-engine.exe') -or (& $has 'native\coroq-engine.exe')) { return (New-Spot 'coroq' 'Coroq' $root '' '' $ver 'no' 'Coroq only loads a mod you add by hand on its own Mods page.') }
    foreach ($x in @('darner.exe', 'darner', 'Darner', 'darner\mods', ''), @('foxhound.exe', 'foxhound', 'FoxHound', 'victory\mods', ''), @('OceanDrive.exe', 'victory', 'Ocean Drive', 'victory\mods', ''), @('MiniXS.exe', 'minixs', 'MiniXS', 'larp\mods', ''), @('victory.exe', 'victory', 'VIctory', 'victory\mods', '')) {
        if (-not (& $has $x[0])) { continue }
        $m = @((Join $Loc $x[3])); if ($x[1] -eq 'minixs' -and -not (Test-Dir $m[0])) { $m = @((Join $root 'mods') | Where-Object { Test-Dir $_ }) + $m }
        return (New-Spot $x[1] $(if ($name) { $name } else { $x[2] }) $root (Join $root $x[0]) $m $(if ($ver) { $ver } else { Get-Ver (Join $root $x[0]) }) 'maybe' $x[4])
    }
    foreach ($r in 'bin\larp.exe', 'larp.exe', 'runtime\bin\larp.exe', 'runtime\larp.exe') {
        if (-not (& $has $r)) { continue }
        $exe = Join $root $r; $dir = [IO.Path]::GetDirectoryName($exe); $base = $(if ([IO.Path]::GetFileName($dir) -eq 'bin') { [IO.Path]::GetDirectoryName($dir) } else { $dir })
        if ((& $has 'Nerr.exe') -and (Test-Dir (Join $root 'runtime\kerosene'))) { return (New-Spot 'nerr' 'Nerr' $root '' '' $ver 'no' 'This version of Nerr only runs the menu it brings itself.') }
        $nerr = (& $has 'Nerr.exe'); $n = [IO.Path]::GetFileName($root)
        $one = New-Spot 'larp' $(if ($name) { $name } elseif ($nerr) { 'Nerr' } else { "Larp ($n)" }) $root $exe @((Join $base 'mods'), $(if ($base -ne $dir) { Join $dir 'mods' })) $(if ($ver) { $ver } else { Get-Ver $exe }) 'maybe' $(if ($nerr) { 'In Nerr, on the Mods page, turn on: Load local DLL and ASI mods.' } else { '' })
        if ($r -like 'runtime*' -and -not $nerr) { $one.hint = '' }
        # A larp that cannot load mods by itself gets the small ViceHook loader beside it. One that can does not need it.
        if (-not $nerr -and -not (Test-Loads $exe)) { $one.loader = Join $dir 'xinput1_4.dll' }
        return $one
    }
    return $null
}
function Find-Americas($file) {
    # Americas Launcher keeps a list of what it installed. Only what is really there counts.
    $c = Read-Json $file; $out = @(); if (-not $c) { return $out }
    $home1 = [IO.Path]::GetDirectoryName([IO.Path]::GetDirectoryName($file)); $or = { param($a, $b) if ("$a") { "$a" } else { Join $home1 $b } }
    $runs = $(if ("$($c.CustomRunnersDir)") { $c.CustomRunnersDir } else { [IO.Path]::GetDirectoryName($file) })
    $rdna = Join $App 'app.vglalala.vodka-rdna\mods'
    foreach ($x in @((& $or $c.LmbDir 'larp-more-better'), 'Larp More Better', ''), @((& $or $c.VodkaInstallDir 'vodka'), 'VODKA', ''), @((Join $runs 'sources\vodka'), 'VODKA, built here', ''), @((& $or $c.VodkaContinuedDir 'vodka-continued'), 'Vodka Continued', ''),
        @((Join $runs 'sources\vodka-rdna'), 'Vodka-RDNA', ''), @((& $or $c.TequilaDir 'tequila-n'), 'Tequila', ''), @((& $or $c.CnfFolder 'CNF-Larp'), 'Larp (CNF)', $c.CnfTag), @((& $or $c.CnfCommunityFolder 'CNF-Larp-Community'), 'Larp (LarpCity)', $c.CnfCommunityTag),
        @((& $or $c.CnfAmdFolder 'CNF-Larp-AMD'), 'Larp AMD', $c.CnfAmdTag), @((& $or $c.CnfGimzzyFolder 'gimzzylarp'), 'Larp (GIMZZY)', $c.CnfGimzzyTag), @((& $or $c.MiniXsLinkedDir 'minixs'), 'MiniXS', ''), @($c.DarnerFolder, 'Darner', $c.DarnerTag),
        @((& $or $c.FoxHoundFolder 'AmericasLauncher\foxhound'), 'FoxHound', ''), @($c.ReVIctoryFolder, 'ReVIctory', $c.ReVIctoryTag), @((Join $Loc 'VIctoryBogdy'), "Bogdy's VIctory", ''), @((Join $Loc 'coroq'), 'Coroq', '')) {
        if (-not "$($x[0])" -or -not (Test-Dir $x[0])) { continue }
        $one = Get-Spot $x[0] $x[1] "$($x[2])"; if (-not $one) { continue }
        if ($x[1] -eq 'Vodka-RDNA') { $one = New-Spot 'vodka-rdna' $x[1] $one.root $one.exe $rdna $one.ver 'maybe' '' }
        if ($x[1] -eq 'ReVIctory') { $one = New-Spot 'revictory' $x[1] $one.root $one.exe (Join $Loc 'revictory\mods') $one.ver 'maybe' 'Set VICTORY_MODS=1 under Launch Overrides in ReVIctory, or it loads no mods.' }
        $out += $one
    }
    foreach ($x in @((Join $Loc 'Suspect'), 'Suspect'), @((Join $App 'app.kovak'), 'Kovak')) { if (Test-Dir $x[0]) { $out += New-Spot 'other' $x[1] $x[0] '' '' '' 'no' "Nobody has tried this kind of menu with $($x[1]) yet, so it is not put there." } }
    return $out
}
function Find-All {
    $am = @(Find-Americas (Join $Loc 'AmericasLauncher\config.json')); $seen = @($am | ForEach-Object { $_.root }); $own = @()
    $spots = @(); foreach ($d in [IO.DriveInfo]::GetDrives()) { if ($d.DriveType -eq 'Fixed' -and $d.IsReady) { $spots += $d.RootDirectory.FullName; $spots += (Join $d.RootDirectory.FullName 'Games') } }
    $spots += [Environment]::GetFolderPath('Desktop'), (Join $env:USERPROFILE 'Downloads'), [Environment]::GetFolderPath('MyDocuments'), (Join $Loc 'Programs'), $Loc, $env:ProgramFiles
    if ($env:NM_SPOTS) { $spots = $env:NM_SPOTS.Split('|') }   # for tests
    $not = 'backup|rollback|^Temp$|^Packages$|^Microsoft$|^NocatVIMP$|^VI-MP$|^nocat menu$|^AmericasLauncher$'
    foreach ($p in ($spots | Where-Object { $_ } | Select-Object -Unique)) {
        foreach ($a in @(Get-ChildItem -LiteralPath $p -Directory -ErrorAction SilentlyContinue)) {
            if ($a.Name -match $not) { continue }
            $one = $null; try { $one = Get-Spot $a.FullName } catch { Write-Log "$($a.FullName): $($_.Exception.Message)" }
            if ($one) { $own += $one; continue }
            if ($a.Name -match '^(Windows|Program Files.*|ProgramData|Users|\$.*)$') { continue }
            foreach ($b in @(Get-ChildItem -LiteralPath $a.FullName -Directory -ErrorAction SilentlyContinue)) { if ($b.Name -notmatch $not) { try { $one = Get-Spot $b.FullName; if ($one) { $own += $one } } catch { } } }
        }
    }
    $own = @($own | Where-Object { $seen -notcontains $_.root } | Sort-Object root -Unique | Sort-Object @{ e = 'has'; Descending = $true }, name)
    return @{ americas = $am; own = $own }
}
function Get-Chosen($p) {
    # A folder somebody picked by hand: the launcher's, one inside it, or a mods folder.
    if (-not "$p" -or -not (Test-Dir $p)) { return $null }
    $p = [IO.Path]::GetFullPath($p).TrimEnd('\')
    $am = Join $p 'LauncherData\AmericasLauncher\config.json'; if (Test-File $am) { return @(Find-Americas $am) }
    $q = $p; foreach ($i in 1..3) { $one = Get-Spot $q; if ($one) { return @($one) }; $q = [IO.Path]::GetDirectoryName($q); if (-not $q) { break } }
    if ([IO.Path]::GetFileName($p) -eq 'mods') { $one = New-Spot 'folder' 'This mods folder' ([IO.Path]::GetDirectoryName($p)) '' $p '' 'maybe' ''; return @($one) }
    return $null
}
function Get-Running($one) {
    # Is the launcher, or the game it runs, open? By its folder. Where Windows does not say the folder, by its name.
    $under = $one.root + '\'; $shared = -not "$($one.mods)".StartsWith($under, [StringComparison]::OrdinalIgnoreCase); $out = @()
    foreach ($p in [Diagnostics.Process]::GetProcesses()) {
        $f = $null; try { $f = $p.MainModule.FileName } catch { }
        if ($env:NM_GAMES -and -not "$f".StartsWith($env:NM_GAMES, [StringComparison]::OrdinalIgnoreCase)) { continue }   # for tests
        if ("$f".StartsWith($under, [StringComparison]::OrdinalIgnoreCase)) { $out += $p.ProcessName; continue }
        if (($Games -contains $p.ProcessName) -and (-not $f -or ($shared -and $p.ProcessName -eq [IO.Path]::GetFileNameWithoutExtension("$($one.exe)")))) { $out += $p.ProcessName }
    }
    return @($out | Select-Object -Unique)
}

# ---- the version of the game ----
function Get-Stamp($exe) {
    # When the game was built, from the first lines of its program file. The menu knows the game by the same number.
    try { $f = [IO.File]::Open($exe, 'Open', 'Read', 'ReadWrite'); try { $r = New-Object IO.BinaryReader($f); if ($r.ReadUInt16() -ne 0x5A4D) { return 0 }; $f.Position = 0x3C; $at = $r.ReadUInt32(); $f.Position = $at; if ($r.ReadUInt32() -ne 0x4550) { return 0 }; $f.Position = $at + 8; return [long]$r.ReadUInt32() } finally { $f.Dispose() } } catch { return 0 }
}
function Find-Game($one) {
    $files = @(Get-ChildItem -LiteralPath $one.root -File -ErrorAction SilentlyContinue | Where-Object { $_.Extension -in '.toml', '.ini', '.json' -and $_.Length -lt 1MB } | ForEach-Object { $_.FullName })
    $files += (Join $App 'app.skuza.vodka\launcher-config.json'), (Join $App 'app.vglalala.vodka-rdna\launcher-config.json'), (Join $Loc 'AmericasLauncher\config.json')
    foreach ($f in $files) {
        if (-not (Test-File $f)) { continue }
        $t = [regex]::Replace([IO.File]::ReadAllText($f), '\\u00([0-7][0-9a-fA-F])', { param($x) [string][char][Convert]::ToInt32($x.Groups[1].Value, 16) })
        foreach ($m in @([regex]::Matches($t, '[A-Za-z]:[\\/][^"''\r\n<>|*?]+')) + @([regex]::Matches($t, '[A-Za-z]:[\\/][^"\r\n<>|*?]+'))) {
            $p = $m.Value.Trim(" '`t").Replace('\\', '\').Replace('/', '\')
            foreach ($t in $p, "$p\.."  ) { $g = Join $t 'game_scarlett_master.exe'; if (Test-File $g) { return $g } }
        }
    }
    foreach ($t in 'game', '..\game') { $g = Join $one.root "$t\game_scarlett_master.exe"; if (Test-File $g) { return $g } }
    return $null
}

# ---- putting the menu in ----
function Read-State($p) { $one = Read-Json (Join $p 'nocat backup\state.json'); $h = @{ files = @{}; first = @{}; moved = @(); toml = ''; loader = '' }; if ($one -and $one.format -eq 1) { foreach ($k in 'files', 'first') { if ($one.$k) { foreach ($x in $one.$k.PSObject.Properties) { $h[$k][$x.Name] = $x.Value } } }; $h.moved = @($one.moved | Where-Object { $_ }); $h.toml = "$($one.toml)"; $h.loader = "$($one.loader)"; $h.build = $one.build; $h.version = $one.version }; return $h }
function Start-Change($p) { $script:Undo = New-Object Collections.Stack; $script:UndoDir = Join $p ('nocat backup\undo-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)); [void][IO.Directory]::CreateDirectory($script:UndoDir); $script:UndoN = 0; $script:UndoList = Join $script:UndoDir 'list.txt'
    if ($S) { $S.Busy = $true; if ($S.Closing) { $S.Busy = $false; Remove-Dir $script:UndoDir; Stop-Here 'The window was closed. Nothing was changed.' } }   # closed just before: do not begin
}
function Add-Undo($n, $file) { [IO.File]::AppendAllText($script:UndoList, "$n`t$file`r`n", $Utf8) }   # written before each step, so that a change cut off by a power cut can be undone at the next start
function Repair-Half($one) {
    # A change that was cut off (power, a killed program): put back as it was before it began.
    if (-not $one.mods) { return }; $p = [IO.Path]::GetDirectoryName($one.mods); $b = Join $p 'nocat backup'; if (-not (Test-Dir $b)) { return }
    foreach ($d in [IO.Directory]::GetDirectories($b, 'undo-*')) {
        $l = Join $d 'list.txt'; if (-not (Test-File $l)) { try { Remove-Dir $d } catch { }; continue }
        if (@(Get-Running $one).Count) { return }
        $all = @([IO.File]::ReadAllLines($l, $Utf8) | Where-Object { $_ }); [Array]::Reverse($all); $bad = $false; Write-Log "a change was cut off: $($all.Count) steps are undone, $d"
        foreach ($x in $all) {
            $n, $f = $x.Split("`t", 2); if (-not $f) { continue }; $f = [IO.Path]::GetFullPath($f)
            if (-not ($f.StartsWith("$p\", [StringComparison]::OrdinalIgnoreCase) -or $f.StartsWith("$($one.root)\", [StringComparison]::OrdinalIgnoreCase))) { continue }
            try { if ($n -eq '-') { if (Test-File $f) { Set-Plain $f; [IO.File]::Delete($f) } } elseif ($n -match '^\d+$') { $k = Join $d $n; if (Test-File $k) { if (Test-File $f) { Set-Plain $f; [IO.File]::Delete($f) }; [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($f)); [IO.File]::Move($k, $f) } } } catch { $bad = $true; Write-Log "not undone: $f $($_.Exception.Message)" }
        }
        if (-not $bad) { Remove-Dir $d }
    }
}
function Set-Aside($file) { $script:UndoN++; $k = Join $script:UndoDir "$($script:UndoN)"; Add-Undo $script:UndoN $file; Set-Plain $file; [IO.File]::Move($file, $k); $script:Undo.Push(@($file, $k)) }
function Put-File($from, $to) { if (Test-File $to) { Set-Aside $to }; Add-Undo '-' $to; $script:Undo.Push(@($to, $null)); [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to)); [IO.File]::Copy($from, $to, $true); Set-Plain $to }
function Move-File($from, $to) { Put-File $from $to; Set-Aside $from }
function Stop-Change($good) {
    if (-not $good) { while ($script:Undo.Count) { $u = $script:Undo.Pop(); try { if (Test-File $u[0]) { [IO.File]::Delete($u[0]) }; if ($u[1]) { [IO.File]::Move($u[1], $u[0]) } } catch { Write-Log "NOT put back: $($u[0]) (kept in $($u[1])): $($_.Exception.Message)"; $script:Bad = $true } } }
    if ($script:UndoDir -and -not ($script:Bad)) { try { if (Test-File $script:UndoList) { [IO.File]::Delete($script:UndoList) }; Remove-Dir $script:UndoDir } catch { } }
    $script:Undo = $null; if ($S) { $S.Busy = $false }
}
function Test-Write($one, $p) {
    foreach ($d in @($p, $one.mods, $(if ($one.loader) { [IO.Path]::GetDirectoryName($one.loader) }))) {
        if (-not $d) { continue }
        try { [void][IO.Directory]::CreateDirectory($d); $f = Join $d ('nocat-' + [Guid]::NewGuid().ToString('N') + '.tmp'); [IO.File]::WriteAllText($f, 'x'); [IO.File]::Delete($f) }
        catch { Write-Log "cannot write: $d $($_.Exception.Message)"; Stop-Here "Windows does not let this program write in $d. Move your launcher to a normal folder such as C:\Games, or allow writing there, then try again. Nothing was changed." }
    }
}
function Save-Copy($one, $p) {
    # A copy of the mods folder as it is now. The last three are kept.
    $b = Join $p 'nocat backup'; $stamp = Get-Date -Format 'yyyy-MM-dd HH.mm.ss'; $to = Join $b $stamp; if (Test-Dir $to) { Start-Sleep 1; $stamp = Get-Date -Format 'yyyy-MM-dd HH.mm.ss'; $to = Join $b $stamp }
    $all = @(); if (Test-Dir $one.mods) { $all = @(Get-Inner $one.mods) }; $size = 0L; foreach ($f in $all) { $size += (New-Object IO.FileInfo($f)).Length }
    $free = 100GB; try { $free = (New-Object IO.DriveInfo([IO.Path]::GetPathRoot($p))).AvailableFreeSpace } catch { }
    $big = $size -gt 1GB; if ($big) { $all = @($all | Where-Object { $r = $_.Substring($one.mods.Length + 1); $r -match '^nocat\\' -or $r -match '^[^\\]+\.(asi|dll|ini|toml|json|txt)$' }); $size = 0L; foreach ($f in $all) { $size += (New-Object IO.FileInfo($f)).Length } }
    if ($free -lt $size + 200MB) { Stop-Here 'There is not enough room on this drive for a backup and the menu. Nothing was changed.' }
    $by = @($(Join $one.root 'lmb.toml'), $one.loader | Where-Object { Test-File $_ }); if (-not $all.Count -and -not $by.Count) { return '' }
    Tell 'Making a backup of your mods folder' $to; $n = 0L; $part = "$to.part"
    foreach ($d in [IO.Directory]::GetDirectories([IO.Directory]::CreateDirectory($b).FullName, '*.part')) { try { Remove-Dir $d } catch { } }
    foreach ($f in $all) { Copy-File $f (Join $part $f.Substring($one.mods.Length + 1)); $n += (New-Object IO.FileInfo($f)).Length; Set-Part $n $size ('{0:N0} of {1:N0} MB' -f ($n / 1MB), ($size / 1MB)) }
    foreach ($f in $by) { Copy-File $f (Join $part ('beside mods\' + [IO.Path]::GetFileName($f))) }
    [IO.Directory]::Move($part, $to); if ($big) { Write-Log 'large mods folder: only programs, settings and the menu were copied, big files are never touched' }
    foreach ($d in @([IO.Directory]::GetDirectories($b) | Where-Object { [IO.Path]::GetFileName($_) -match '^\d{4}-\d\d-\d\d \d\d\.\d\d\.\d\d$' } | Sort-Object -Descending | Select-Object -Skip 3)) { try { Remove-Dir $d } catch { } }
    return $to
}
$Others = @(@('^kerosene', 'Kerosene'), @('^menyoo', 'Menyoo'), @('^riptide', 'Riptide'), @('^octane', 'Octane'), @('^skyline', 'Skyline'), @('^cookie', 'Cookie'), @('^worldsmith', 'Worldsmith'), @('^overkill', 'Overkill'), @('^vicemenu', 'ViceMenu'), @('^vise', 'VISE'), @('^nmodmenu', 'NModMenu'), @('^mk ?trainer', 'MK Trainer'))
function Test-Ours($p) { return ((Test-File $p) -and ((Get-Sha $p) -eq (Get-LoaderSha) -or "$([Diagnostics.FileVersionInfo]::GetVersionInfo($p).ProductName)" -match 'ViceHook')) }
function Get-LoaderSha { if (-not $script:LSha) { $h = [Security.Cryptography.SHA256]::Create(); $script:LSha = ([BitConverter]::ToString($h.ComputeHash([byte[]](Get-Inside 'xinput1_4.dll'))) -replace '-').ToLower(); $h.Dispose() }; return $script:LSha }
function Get-Rest($mods) { return @([IO.Directory]::GetFiles($mods) | Where-Object { $_ -match '\.(asi|dll)$' -and [IO.Path]::GetFileName($_) -ne 'ViceHook.dll' }).Count }   # mods of others that may need ViceHook
function Get-FileVer($p) { try { $v = [Diagnostics.FileVersionInfo]::GetVersionInfo($p); return (New-Object Version($v.FileMajorPart, $v.FileMinorPart, $v.FileBuildPart, $v.FilePrivatePart)) } catch { return (New-Object Version(0, 0)) } }
function Test-ViceHook($p) { return ([Diagnostics.FileVersionInfo]::GetVersionInfo($p).ProductName -eq 'ViceHook') }
function Test-Closed($one) {
    while ($true) {
        $r = @(Get-Running $one); if (-not $r.Count) { return $true }
        if ((Ask-Pick "Close $($one.name) first" "Still open: $($r -join ', '). Close the game and the launcher, then press Try again. This program never closes them for you." @('Try again', 'again', 'Go back', 'back')) -eq 'back') { return $false }
        if ($Quiet) { return $false }
    }
}
function Install-Menu($one) {
    if ($one.ok -eq 'no') { [void](Ask-Pick "The menu does not work with $($one.name)" $one.hint @('Go back', 'back')); return $false }
    if ($one.native -and (Ask-Pick 'This version may not start with the menu' 'Larp More Better 0.9 stops at the start for many people as soon as ViceHook is in its mods folder, and the menu needs ViceHook. Version 0.8.1 works. If it does not start, open this file again and press Remove.' @('Go back', 'back', 'Install anyway', 'anyway')) -ne 'anyway') { return $false }
    Set-Range 0 5; Tell 'Checking your game'; $g = Find-Game $one; $stamp = 0; $gn = ''; if ($g) { $stamp = Get-Stamp $g; $x = Join ([IO.Path]::GetDirectoryName($g)) 'appxmanifest.xml'; if ((Test-File $x) -and [IO.File]::ReadAllText($x) -match '<Identity[^>]*\sVersion="([\d.]{1,20})"') { $gn = $Matches[1] } }
    Write-Log "game: $g stamp $stamp version $gn"
    if (-not (Test-Closed $one)) { return $false }
    Set-Range 5 50; $k = Get-Pack; $have = (Read-State ([IO.Path]::GetDirectoryName($one.mods))).build
    if ($have -and $one.has -and $have -gt $k.list.build) { Stop-Here "You already have a newer menu. $($script:Offline) This file could only get $($k.list.version), so nothing was changed." }
    $want = [long]$k.list.game.stamp; $script:After = ''
    if ($g -and $stamp -ne $want) {
        if ((Ask-Pick 'Your game is another version' "The menu is made for GTA VI $($k.list.game.name). $(if ($gn -and $gn -ne $k.list.game.name) { "You have $gn." } else { 'Yours is a different build.' }) Parts of the menu may not work, or the game may crash." @('Go back', 'back', 'Install anyway', 'anyway')) -ne 'anyway') { return $false }
    } elseif (-not $g) { $script:After = "Your game was not found, so its version was not checked. The menu needs $($k.list.game.name)." }
    $mods = $one.mods; $p = [IO.Path]::GetDirectoryName($mods); $new = Join $k.dir 'mods'; $aside = @()
    Test-Write $one $p; Repair-Half $one
    # Other menus, and second copies of this one
    $top = @(); if (Test-Dir $mods) { $top = @([IO.Directory]::GetFiles($mods) | Where-Object { $_ -match '\.(asi|dll)$' }) }
    $found = @{}; foreach ($f in $top) { $n = [IO.Path]::GetFileName($f); if ($n -match '^nocat.+\.asi$') { $aside += $f }; foreach ($o in $Others) { if ($n -match $o[0]) { $found[$o[1]] = @($found[$o[1]] | Where-Object { $_ }) + $f } } }
    if ($found.Count) {
        $names = @($found.Keys | Sort-Object) -join ' and '
        $a = Ask-Pick "$names $(if ($found.Count -gt 1) { 'are' } else { 'is' }) in there too" "Two menus at once can answer the same buttons and get in each other's way. Moved aside, $(if ($found.Count -gt 1) { 'they wait' } else { 'it waits' }) in 'nocat backup' and $(if ($found.Count -gt 1) { 'come' } else { 'comes' }) back when you remove this menu." @("Move $names aside", 'aside', 'Keep both', 'both', 'Go back', 'back')
        if ($a -eq 'back') { return $false }; if ($a -eq 'aside') { foreach ($v in $found.Values) { $aside += $v } }
    }
    $doLoader = $false
    if ($one.loader) {
        $doLoader = $true; $now = $one.loader; $ours = $(if ($k.loader) { Join $k.dir 'bin\xinput1_4.dll' } else { $x = Join $k.dir 'bin\xinput1_4.dll'; [void][IO.Directory]::CreateDirectory((Join $k.dir 'bin')); [IO.File]::WriteAllBytes($x, (Get-Inside 'xinput1_4.dll')); $x })
        if (Test-File $now) {
            if (Test-Ours $now) { $doLoader = $false }   # a loader for ViceHook is there already
            elseif ((Ask-Pick 'Another mod uses the same file' "There is an xinput1_4.dll beside $($one.name) that belongs to another mod. The menu needs its own there. The other one is kept in 'nocat backup' and comes back when you remove the menu, but until then that mod does not run." @('Go back', 'back', 'Swap it', 'swap')) -ne 'swap') { return $false }
        }
    }
    $sub = Join $p '..\mods\ViceHook.dll'; if ($one.loader -and [IO.Path]::GetDirectoryName($one.loader) -eq $p -and (Test-File $sub)) { $script:After = "There is a second ViceHook in $([IO.Path]::GetDirectoryName($sub)). If the menu does not open, move that one away." }
    if (-not (Test-Closed $one)) { return $false }
    Set-Range 50 70; $copy = Save-Copy $one $p
    Set-Range 70 100; Tell 'Putting the menu in' $mods; $st = Read-State $p; $files = @{}; $keep = Join $p 'nocat backup\before'
    Start-Change $p; $good = $false
    try {
        foreach ($f in $aside) { $n = $f.Substring($p.Length + 1); if (-not (Test-File $f)) { continue }; Move-File $f (Join $p "nocat backup\moved\$n"); if ([IO.Path]::GetFileName($f) -notmatch '^nocat' -and $st.moved -notcontains $n) { $st.moved = @($st.moved) + $n } }
        $all = @(Get-Inner $new); $i = 0
        foreach ($f in $all) {
            $i++; Set-Part $i $all.Count; $r = $f.Substring($new.Length + 1); $to = Join $mods $r; $sha = Get-Sha $f; $has = Test-File $to
            if ($r -match '(^|\\)settings\.ini$') { continue }
            if ($r -eq 'ViceHook.dll' -and $has) {
                $now = Get-Sha $to
                if ($now -ne $sha) {
                    if ((Test-ViceHook $to) -and (Get-FileVer $to) -ge (Get-FileVer $f)) { Write-Log 'the ViceHook that is there is as new or newer: kept'; if ($st.files[$r]) { $files[$r] = $st.files[$r] }; continue }
                    if (-not $st.files[$r] -and -not $st.first[$r]) { Put-File $to (Join $keep $r); $st.first[$r] = 'kept' }
                } elseif (-not $st.files[$r]) { continue }   # the same one, but not from us
            } elseif ($has) {
                $now = Get-Sha $to; if ($now -eq $sha) { $files[$r] = $sha; continue }
                if ($st.files[$r] -eq $sha) { $files[$r] = $sha; continue }   # changed by its owner since, and the menu brings nothing new for it
            }
            Put-File $f $to; $files[$r] = $sha
        }
        foreach ($r in @($st.files.Keys)) { $to = Join $mods $r; if (-not $files.ContainsKey($r) -and (Test-File $to) -and $r -ne 'ViceHook.dll' -and (Get-Sha $to) -eq $st.files[$r]) { Set-Aside $to } }   # of an older menu, not needed any more
        # Settings from before the menu was removed, or from the older place in Larp More Better
        foreach ($d in (Join $p 'nocat backup\settings'), $(if ($one.native) { Join $one.root 'bin\mods\nocat' })) { if ($d -and (Test-Dir $d)) { foreach ($f in @(Get-Inner $d)) { $to = Join $mods ('nocat\' + $f.Substring($d.Length + 1)); if (-not (Test-File $to)) { Put-File $f $to } } } }
        if ($doLoader) {
            if (Test-File $one.loader) { $old = Join $keep 'xinput1_4.dll'; if (Test-File $old) { Move-File $old (Join $keep "xinput1_4 $(Get-Date -Format 'yyyy-MM-dd HH.mm.ss').dll") }; Put-File $one.loader $old; $st.first['xinput1_4.dll'] = 'kept' }
            Put-File $ours $one.loader; $st.loader = $one.loader.Substring($p.Length + 1)
        }
        $toml = Join $one.root 'lmb.toml'
        if ($one.kind -eq 'lmb' -and (Test-File $toml)) {
            $b = [IO.File]::ReadAllBytes($toml); $t = $Utf8.GetString($b); $nl = $(if ($t.Contains("`r`n")) { "`r`n" } else { "`n" })
            if ($t -notmatch '(?m)^\s*"?LARP_PLUGIN_HOST"?\s*=') {
                $line = 'LARP_PLUGIN_HOST = "ViceHook.dll"'; $m = [regex]::Match($t, '(?m)^[ \t]*\[overrides\][^\r\n]*(\r?\n|$)')
                if ($m.Success) { $at = $m.Index + $m.Length; $t = $t.Substring(0, $at) + $(if ($m.Groups[1].Length) { '' } else { $nl }) + $line + $nl + $t.Substring($at) } else { $t = $t.TrimEnd() + "$nl$nl[overrides]$nl$line$nl" }
                $tmp = Join $script:UndoDir 'lmb.toml'; [IO.File]::WriteAllText($tmp, $t, $Utf8); Put-File $tmp $toml; $st.toml = 'added'
            }
        }
        $o = [ordered]@{ format = 1; build = $k.list.build; version = $k.list.version; made = (Get-Date -Format 's'); launcher = $one.name; files = $files; first = $st.first; moved = @($st.moved); loader = $st.loader; toml = $st.toml }
        $tmp = Join $script:UndoDir 'state.json'; [IO.File]::WriteAllText($tmp, (ConvertTo-Json -InputObject $o -Depth 4), $Utf8); Put-File $tmp (Join $p 'nocat backup\state.json')
        foreach ($r in $files.Keys) { if (-not (Test-File (Join $mods $r))) { throw "$r disappeared right after it was copied. A virus scanner may have taken it." } }
        if ($env:NM_KILL) { [Diagnostics.Process]::GetCurrentProcess().Kill() }; if ($env:NM_BREAK) { throw 'broken on purpose' }   # for tests
        $good = $true
    } catch { $script:Why = $_.Exception.Message; Write-Log "install broke: $($script:Why) line $($_.InvocationInfo.ScriptLineNumber)" } finally { Stop-Change $good }
    if (-not $good) { Stop-Here "$($script:Why) $(if ($script:Bad) { "Not everything could be put back by itself: your files are in $(Join $p 'nocat backup')." } else { 'Everything was put back as it was.' })" }
    if ($copy) { Write-Log "backup: $copy" }
    return $true
}
function Remove-Menu($one) {
    $mods = $one.mods; $p = [IO.Path]::GetDirectoryName($mods); $st = Read-State $p
    if ((Ask-Pick "Remove the menu from $($one.name)?" "Your menu settings are kept in 'nocat backup' in case you want it again.$(if ($st.moved.Count) { ' What was moved aside comes back.' })" @('Remove', 'remove', 'Go back', 'back')) -ne 'remove') { return $false }
    if (-not (Test-Closed $one)) { return $false }
    Test-Write $one $p; Repair-Half $one; $st = Read-State $p; Set-Range 0 50; [void](Save-Copy $one $p); Set-Range 50 100; Tell 'Taking the menu out' $mods
    Start-Change $p; $good = $false
    try {
        foreach ($f in @((Join $mods 'nocat.asi'))) { if (Test-File $f) { Set-Aside $f } }
        $dir = Join $mods 'nocat'
        if (Test-Dir $dir) { foreach ($f in @(Get-Inner $dir)) { $r = $f.Substring($mods.Length + 1); if ($st.files[$r] -and $st.files[$r] -eq (Get-Sha $f)) { Set-Aside $f } else { Move-File $f (Join $p ('nocat backup\settings\' + $f.Substring($dir.Length + 1))) } } }
        foreach ($r in @($st.files.Keys)) { $f = Join $mods $r; if ($r -ne 'ViceHook.dll' -and $r -notmatch '^nocat\\' -and (Test-File $f) -and (Get-Sha $f) -eq $st.files[$r]) { Set-Aside $f } }
        foreach ($n in $st.moved) { $f = Join $p "nocat backup\moved\$n"; $to = Join $p $n; if ((Test-File $f) -and -not (Test-File $to)) { Move-File $f $to } }
        $rest = Get-Rest $mods; $done = @('ViceHook.dll'); $v = Join $mods 'ViceHook.dll'; $keep = Join $p 'nocat backup\before'
        $mine = $st.files['ViceHook.dll'] -and (Test-File $v) -and (Get-Sha $v) -eq $st.files['ViceHook.dll']
        if ($mine) { if (Test-File (Join $keep 'ViceHook.dll')) { Put-File (Join $keep 'ViceHook.dll') $v } elseif (-not $rest) { Set-Aside $v } }
        if ($st.loader) {
            $l = Join $p $st.loader; $old = Join $keep 'xinput1_4.dll'
            if ((Test-File $l) -and -not (Test-Ours $l)) { Write-Log 'xinput1_4.dll belongs to another mod by now: left alone' }
            elseif (Test-File $old) { Put-File $old $l; $done += 'xinput1_4.dll' } elseif (-not $rest -and (Test-File $l)) { Set-Aside $l }
        }
        $toml = Join $one.root 'lmb.toml'
        if ($st.toml -eq 'added' -and -not $rest -and (Test-File $toml)) { $t = $Utf8.GetString([IO.File]::ReadAllBytes($toml)); $n = [regex]::Replace($t, '(?m)^LARP_PLUGIN_HOST = "ViceHook\.dll"\r?\n?', ''); if ($n -ne $t) { $tmp = Join $script:UndoDir 'lmb.toml'; [IO.File]::WriteAllText($tmp, $n, $Utf8); Put-File $tmp $toml } }
        foreach ($f in @(Join $p 'nocat backup\state.json') + @($done | ForEach-Object { Join $keep $_ })) { if (Test-File $f) { Set-Aside $f } }
        if ($env:NM_KILL) { [Diagnostics.Process]::GetCurrentProcess().Kill() }; if ($env:NM_BREAK) { throw 'broken on purpose' }
        $good = $true
    } catch { $script:Why = $_.Exception.Message; Write-Log "remove broke: $($script:Why) line $($_.InvocationInfo.ScriptLineNumber)" } finally { Stop-Change $good }
    if (-not $good) { Stop-Here "$($script:Why) $(if ($script:Bad) { "Not everything could be put back by itself: your files are in $(Join $p 'nocat backup')." } else { 'Everything was put back as it was.' })" }
    foreach ($d in 'nocat', 'licenses') { $d = Join $mods $d; if (Test-Dir $d) { foreach ($x in @([IO.Directory]::GetDirectories($d, '*', 'AllDirectories') | Sort-Object Length -Descending) + $d) { try { [IO.Directory]::Delete($x) } catch { } } } }   # only empty ones go
    return $true
}

# ---- what happens, in order ----
function Start-All {
    if (-not $script:Lists) { Set-Range 0 0; Tell 'Looking for launchers on this PC'; Find-News }
    $extra = @(); $say = ''
    while ($true) {
        Set-Range 0 0; Tell 'Looking for launchers on this PC'; $all = Find-All; foreach ($x in @($all.own) + @($all.americas) + $extra) { if ($x) { try { Repair-Half $x; $x.has = Test-File (Join $x.mods 'nocat.asi') } catch { Write-Log "repair: $($_.Exception.Message)" } } }; $rows = @(); $spots = @{}
        $row = { param($one)
            $st = Read-State $(if ($one.mods) { [IO.Path]::GetDirectoryName($one.mods) }); $new = $script:Lists | Select-Object -First 1
            $g = $(if ($one.ok -eq 'no') { 'does not work here' } elseif ($one.has) { if ($st.build -and $new -and $st.build -ge $new.build) { 'menu is in' } elseif ($st.build) { "menu $($st.version) is in" } else { 'menu is in' } } elseif ($one.native) { 'may not start' } elseif ($one.ok -eq 'maybe') { 'not tried by us' } else { '' })
            @{ t = ("$($one.name) $($one.ver)").Trim(); s = $one.root; g = $g; out = $one.has; ok = $(if ($one.ok -eq 'no') { 'Why not?' } elseif ($one.has) { if ($st.build -and $new -and $st.build -ge $new.build) { 'Install again' } else { 'Update' } } else { 'Install' }) } }
        foreach ($one in $extra) { $spots[$rows.Count] = $one; $rows += & $row $one }
        $own = @($all.own | Where-Object { @($extra | ForEach-Object { $_.root }) -notcontains $_.root }); foreach ($one in $own) { $spots[$rows.Count] = $one; $rows += & $row $one }
        $am = @($all.americas | Where-Object { @($extra | ForEach-Object { $_.root }) -notcontains $_.root })
        if ($am.Count) { $rows += @{ head = $true; t = 'Americas Launcher' }; foreach ($one in $am) { $spots[$rows.Count] = $one; $rows += & $row $one } }
        if (-not $rows.Count) {
            if ((Ask-Pick 'No launcher found' 'Choose the folder your launcher is in, the one with larp.exe, vodka.exe or another program of that kind.' @('Choose a folder', 'folder', 'Close', 'close')) -ne 'folder') { return 'closed' }
            $a = 'folder'
        } elseif ($Quiet) {
            foreach ($i in ($spots.Keys | Sort-Object)) { $r = $rows[$i]; Write-Host "ROW $($r.t) | $($r.s) | $($r.g) | $($spots[$i].mods) | $($spots[$i].loader)" }
            $a = 'close'; foreach ($i in $spots.Keys) { if ($spots[$i].root -eq $env:NM_ROOT) { $a = "$env:NM_DO $i" } }; if ($env:NM_FOLDER -and $a -eq 'close') { $a = 'folder' }
            if ($a -eq 'close') { return 'closed' }
        } else { $a = Ask-Launcher $rows }
        if ($a -eq 'folder') {
            $f = $(if ($Quiet) { $env:NM_FOLDER } else { Pick-Folder 'Choose the folder of your launcher' }); if (-not $f) { continue }
            $x = Get-Chosen $f; if ($x) { $extra = @($x) + @($extra | Where-Object { @($x | ForEach-Object { $_.root }) -notcontains $_.root }); if ($Quiet) { $env:NM_ROOT = @($x)[0].root; $env:NM_FOLDER = '' }; continue }
            [void](Ask-Pick 'No launcher in that folder' "$f has no launcher in it that this program knows. Choose the folder with larp.exe, vodka.exe or another program of that kind, or its mods folder." @('Go back', 'back')); if ($Quiet) { return 'failed' }; continue
        }
        if ("$a" -notmatch '^(go|out) (\d+)$') { return 'closed' }
        $do = $Matches[1]; $one = $spots[[int]$Matches[2]]; Write-Log "$do $($one.name) $($one.ver) in $($one.root), mods $($one.mods)"
        if ($do -eq 'go') {
            if (-not (Install-Menu $one)) { if ($Quiet) { return 'back' }; continue }
            $key = $(if ($Keys[$one.kind]) { $Keys[$one.kind] } else { 'F4' }); if ($S) { $S.Percent = 100 }
            $t = "Start $($one.name) as always. In the game, hold RB (R1 on PlayStation, R on Switch) and press D-pad up, or press $key.$(if ($one.hint) { ' ' + $one.hint })$(if ($script:After) { ' ' + $script:After }) If the launcher updates itself and the menu is gone, open this file again."
            if ($script:Offline) { $t += " $($script:Offline) This is the newest menu that was on this PC, $($script:Pack.list.version)." }
            $a = Ask-Pick 'The menu is in' $t @('Close', 'done', 'Another launcher', 'more')
        } else {
            if (-not (Remove-Menu $one)) { if ($Quiet) { return 'back' }; continue }
            if ($S) { $S.Percent = 100 }; $a = Ask-Pick 'The menu is out' "$($one.name) is as it was before. Your menu settings are in 'nocat backup', beside its mods folder." @('Close', 'done', 'Another launcher', 'more')
        }
        if ($Quiet -or $a -ne 'more') { return 'done' }
    }
}

function Start-Work {
    $lock = New-Object Threading.Mutex($false, 'Local\NocatMenuInstaller'); $got = $false
    try { $got = $lock.WaitOne(3000) } catch [Threading.AbandonedMutexException] { $got = $true }
    if (-not $got) { if ($Quiet) { Write-Host 'This is already open.' } else { [void](Ask-Pick 'This is already open' 'Look for its window in the taskbar.' @('Close', 'close')) }; return 'open' }
    try {
        if (Test-Dir $Store) { foreach ($d in [IO.Directory]::GetDirectories($Store, 'new-*')) { try { Remove-Dir $d } catch { } } }
        while ($true) {
            try { return (Start-All) } catch {
                $m = "$($_.Exception.Message)"; Write-Log "stopped: $m line $($_.InvocationInfo.ScriptLineNumber)"; if ($m.StartsWith('STOP:')) { $m = $m.Substring(5) } else { $m += ' Nothing was changed.' }
                if ($Quiet) { Write-Host "It did not work: $m"; return 'failed' }
                if ($S) { $S.Mood = 'failed' }
                $a = Ask-Pick 'It did not work' $m @('Try again', 'again', 'Close', 'close')
                if ($S) { $S.Mood = 'calm' }; if ($a -eq 'close') { return 'closed' }
                $script:Lists = $null
            }
        }
    } finally {
        try { if ($script:Pack) { Remove-Dir $script:Pack.dir; $script:Pack = $null } } catch { }
        $lock.ReleaseMutex()
    }
}

# ---- the window ----
$Xaml = @'
<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
 Title="nocat menu" Width="700" Height="430" WindowStyle="None" ResizeMode="CanMinimize" WindowStartupLocation="CenterScreen"
 Background="#0A090E" Foreground="#F5F2FA" FontSize="15" FontWeight="Medium" UseLayoutRounding="True" SnapsToDevicePixels="True" TextOptions.TextFormattingMode="Ideal">
 <Window.Resources>
  <Style x:Key="Focus"><Setter Property="Control.Template"><Setter.Value><ControlTemplate><Rectangle Stroke="#F2DF45" StrokeThickness="2"/></ControlTemplate></Setter.Value></Setter></Style>
  <Style TargetType="Button">
   <Setter Property="Background" Value="#211D2E"/><Setter Property="Foreground" Value="#F5F2FA"/><Setter Property="Height" Value="34"/><Setter Property="Padding" Value="14,0"/>
   <Setter Property="FocusVisualStyle" Value="{StaticResource Focus}"/><Setter Property="Cursor" Value="Hand"/>
   <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="Button">
    <Border x:Name="b" Background="{TemplateBinding Background}" Padding="{TemplateBinding Padding}"><ContentPresenter VerticalAlignment="Center" HorizontalAlignment="{TemplateBinding HorizontalContentAlignment}"/></Border>
    <ControlTemplate.Triggers><Trigger Property="IsMouseOver" Value="True"><Setter TargetName="b" Property="Background" Value="#7A4BE8"/></Trigger><Trigger Property="IsEnabled" Value="False"><Setter Property="Opacity" Value="0.4"/></Trigger></ControlTemplate.Triggers>
   </ControlTemplate></Setter.Value></Setter>
  </Style>
  <Style x:Key="Bare" TargetType="Button">
   <Setter Property="Foreground" Value="#B9B2C9"/><Setter Property="FocusVisualStyle" Value="{StaticResource Focus}"/><Setter Property="Cursor" Value="Hand"/>
   <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="Button">
    <Border Background="Transparent"><ContentPresenter VerticalAlignment="Center" HorizontalAlignment="Center"/></Border>
    <ControlTemplate.Triggers><Trigger Property="IsMouseOver" Value="True"><Setter Property="Foreground" Value="#F2DF45"/></Trigger></ControlTemplate.Triggers>
   </ControlTemplate></Setter.Value></Setter>
  </Style>
  <ControlTemplate x:Key="Field" TargetType="Control"><Border Background="{TemplateBinding Background}" BorderBrush="{TemplateBinding BorderBrush}" BorderThickness="{TemplateBinding BorderThickness}" Padding="{TemplateBinding Padding}"><ScrollViewer x:Name="PART_ContentHost"/></Border></ControlTemplate>
  <Style TargetType="ListBoxItem"><Setter Property="FocusVisualStyle" Value="{x:Null}"/><Setter Property="Template"><Setter.Value><ControlTemplate TargetType="ListBoxItem">
   <Border x:Name="b" Background="Transparent" Padding="10,5"><ContentPresenter/></Border>
   <ControlTemplate.Triggers><Trigger Property="IsMouseOver" Value="True"><Setter TargetName="b" Property="Background" Value="#352E4A"/></Trigger><Trigger Property="IsSelected" Value="True"><Setter TargetName="b" Property="Background" Value="#5F30CC"/></Trigger><Trigger Property="IsEnabled" Value="False"><Setter TargetName="b" Property="Background" Value="#151220"/><Setter TargetName="b" Property="Padding" Value="10,4"/></Trigger></ControlTemplate.Triggers>
  </ControlTemplate></Setter.Value></Setter></Style>
 </Window.Resources>
 <Border BorderBrush="#2B263B" BorderThickness="1"><Grid x:Name="Root" Background="#0A090E">
  <Border x:Name="Track" Background="#1B1826" Height="84" VerticalAlignment="Bottom"/>
  <Border x:Name="Bar" Background="#5F30CC" Height="84" Width="0" VerticalAlignment="Bottom" HorizontalAlignment="Left"/>
  <Viewbox Width="333" Height="370" VerticalAlignment="Bottom" HorizontalAlignment="Right" Margin="0,0,-38,0"><Canvas Width="900" Height="1000">
   <Path Fill="#0A090E" Data="M401 170C378 169 358 171 340 176C322 134 298 98 266 64C246 108 238 160 241 214C226 254 230 302 256 336C268 352 282 365 295 374C291 412 262 454 245 508C222 584 214 672 210 762C172 804 146 868 146 930C146 978 168 1000 212 1000L401 1000Z"/>
   <Path Fill="#0A090E" Data="M401 170C378 169 358 171 340 176C322 134 298 98 266 64C246 108 238 160 241 214C226 254 230 302 256 336C268 352 282 365 295 374C291 412 262 454 245 508C222 584 214 672 210 762C172 804 146 868 146 930C146 978 168 1000 212 1000L401 1000Z"><Path.RenderTransform><MatrixTransform Matrix="-1,0,0,1,800,0"/></Path.RenderTransform></Path>
   <Path x:Name="Legs" Fill="#1B1826" Data="M400 780C404 850 405 930 405 1000H395C395 930 396 850 400 780ZM300 800C322 860 326 930 318 1000H308C316 930 316 860 300 800ZM500 800C478 860 474 930 482 1000H492C484 930 484 860 500 800Z"/>
   <Path Stroke="#0A090E" StrokeThickness="50" StrokeStartLineCap="Round" StrokeEndLineCap="Round" Data="M610 966C716 988 806 948 806 858C806 790 748 776 752 708"/>
   <Canvas x:Name="Eyes" Width="900" Height="1000"><Canvas.RenderTransform><ScaleTransform x:Name="Lid" CenterY="268"/></Canvas.RenderTransform>
    <Path Fill="#F2DF45" Data="M276 268C296 232 350 230 372 284C340 304 296 300 276 268Z"/><Path Fill="#F2DF45" Data="M524 268C504 232 450 230 428 284C460 304 504 300 524 268Z"/>
    <Ellipse Fill="#0A090E" Width="20" Height="50" Canvas.Left="315" Canvas.Top="243"/><Ellipse Fill="#0A090E" Width="20" Height="50" Canvas.Left="465" Canvas.Top="243"/>
   </Canvas>
  </Canvas></Viewbox>
  <TextBlock x:Name="Brand" Text="nocat" FontSize="40" FontWeight="SemiBold" Margin="27,12,0,0" HorizontalAlignment="Left" VerticalAlignment="Top"/>
  <StackPanel HorizontalAlignment="Right" VerticalAlignment="Top" Orientation="Horizontal">
   <Button x:Name="Min" Style="{StaticResource Bare}" Width="40" Height="34" AutomationProperties.Name="Minimize"><Rectangle Width="12" Height="1.5" Fill="{Binding Foreground, RelativeSource={RelativeSource AncestorType=Button}}"/></Button>
   <Button x:Name="X" Style="{StaticResource Bare}" Width="40" Height="34" AutomationProperties.Name="Close window"><Path Data="M0 0L11 11M11 0L0 11" StrokeThickness="1.5" Stroke="{Binding Foreground, RelativeSource={RelativeSource AncestorType=Button}}"/></Button>
  </StackPanel>
  <StackPanel x:Name="Body" Margin="28,74,0,0" Width="400" HorizontalAlignment="Left" VerticalAlignment="Top">
   <TextBlock x:Name="Line" FontSize="21" FontWeight="SemiBold" TextWrapping="Wrap" AutomationProperties.LiveSetting="Polite"/>
   <TextBlock x:Name="Note" Foreground="#C6BFD4" FontSize="14" TextWrapping="Wrap" Margin="0,5,0,0"/>
   <StackPanel x:Name="Choices" Margin="0,14,0,0"/>
  </StackPanel>
  <Grid Height="84" VerticalAlignment="Bottom" Margin="28,0,0,0">
   <TextBlock x:Name="Percent" FontSize="38" FontWeight="SemiBold" VerticalAlignment="Center"/>
   <TextBlock x:Name="Detail" FontSize="14" VerticalAlignment="Center" Margin="108,8,0,0"/>
  </Grid>
 </Grid></Border>
</Window>
'@
function Set-Answer($a) { $S.Answer = $a; $Ui.Choices.Children.Clear(); $Ui.Asking = $false; [void]$S.Got.Set() }
function New-Choice($text, $main, $do) {
    $b = New-Object Windows.Controls.Button; $b.Content = $text; $b.HorizontalContentAlignment = 'Left'; $b.Margin = '0,0,0,6'; $b.IsDefault = $main; if ($main) { $b.Background = '#5F30CC' }
    $b.Add_Click($do); return $b
}
function New-Text($text, $size, $color) { $t = New-Object Windows.Controls.TextBlock; $t.Text = $text; $t.FontSize = $size; if ($color) { $t.Foreground = $color }; $t.TextTrimming = 'CharacterEllipsis'; return $t }
function Set-Row {
    $r = $Ui.Rows[$Ui.List.SelectedIndex]; if (-not $r -or $r.head) { return }
    $Ui.Go.Content = $r.ok; $Ui.Out.Visibility = $(if ($r.out) { 'Visible' } else { 'Collapsed' })
}
function Show-Ask($q) {
    $Ui.Asking = $true; $Ui.Line.Text = $q.line; $Ui.Note.Text = $q.note; $Ui.Note.Visibility = $(if ($q.note) { 'Visible' } else { 'Collapsed' }); $p = $Ui.Choices; $p.Children.Clear(); $first = $null
    if ($q.kind -eq 'pick') {
        for ($i = 0; $i -lt $q.choices.Count; $i += 2) { $b = New-Choice $q.choices[$i] ($i -eq 0) { Set-Answer $this.Tag }; $b.Tag = $q.choices[$i + 1]; if ("$($q.note)".Length -gt 260) { $b.Margin = '0,0,0,2' }; [void]$p.Children.Add($b); if (-not $first) { $first = $b } }
    } else {
        $l = New-Object Windows.Controls.ListBox; $l.Height = 156; $l.Background = '#211D2E'; $l.Foreground = '#F5F2FA'; $l.BorderThickness = 0; $l.Margin = '0,0,0,8'; $l.FontSize = 14
        [Windows.Controls.ScrollViewer]::SetHorizontalScrollBarVisibility($l, 'Disabled'); [Windows.Controls.VirtualizingStackPanel]::SetIsVirtualizing($l, $false); $Ui.Rows = $q.items; $Ui.List = $l
        foreach ($x in $q.items) {
            $it = New-Object Windows.Controls.ListBoxItem
            if ($x.head) { $it.IsEnabled = $false; $it.Content = New-Text $x.t 13 '#F2DF45'; [Windows.Automation.AutomationProperties]::SetName($it, $x.t) }
            else {
                $d = New-Object Windows.Controls.DockPanel; $g = New-Text $x.g 13 '#D9D3E6'; $g.Margin = '10,0,0,0'; [Windows.Controls.DockPanel]::SetDock($g, 'Right'); [void]$d.Children.Add($g); $n = New-Text $x.t 15; $n.FontWeight = 'SemiBold'; [void]$d.Children.Add($n)
                $c = New-Object Windows.Controls.StackPanel; [void]$c.Children.Add($d); [void]$c.Children.Add((New-Text $x.s 12.5 '#C6BFD4')); $it.Content = $c; $it.ToolTip = $x.s
                [Windows.Automation.AutomationProperties]::SetName($it, "$($x.t), $($x.g), $($x.s)")
            }
            [void]$l.Items.Add($it)
        }
        [void]$p.Children.Add($l); $r = New-Object Windows.Controls.StackPanel; $r.Orientation = 'Horizontal'; [void]$p.Children.Add($r)
        $Ui.Go = New-Choice 'Install' $true { Set-Answer "go $($Ui.List.SelectedIndex)" }; $Ui.Out = New-Choice 'Remove' $false { Set-Answer "out $($Ui.List.SelectedIndex)" }; $o = New-Choice 'Choose a folder' $false { Set-Answer 'folder' }
        foreach ($b in $Ui.Go, $Ui.Out, $o) { $b.Margin = '0,0,8,0'; [void]$r.Children.Add($b) }
        $l.Add_SelectionChanged({ Set-Row }); $l.SelectedIndex = $(if ($q.items[0].head) { 1 } else { 0 }); Set-Row; $first = $l.Items[$l.SelectedIndex]
    }
    if ($first) { $first.UpdateLayout(); [void]$first.Focus() }
}
function Show-Window($code) {
    Add-Type -AssemblyName PresentationFramework, PresentationCore, WindowsBase
    [Windows.Media.RenderOptions]::ProcessRenderMode = 'SoftwareOnly'   # a small flat window: nothing for the graphics card
    $w = [Windows.Markup.XamlReader]::Parse($Xaml); $script:Ui = @{ Asking = $false; Bar1 = 0.0; Tick = 0; Win = $w }
    foreach ($n in 'Root', 'Bar', 'Legs', 'Lid', 'Brand', 'Min', 'X', 'Line', 'Note', 'Choices', 'Percent', 'Detail') { $Ui[$n] = $w.FindName($n) }
    try {
        $look = Join-Path ([IO.Path]::GetTempPath()) 'nocat-menu-look'; [void](New-Item -ItemType Directory -Force -Path $look)
        foreach ($f in 'Barlow-Medium.ttf', 'Barlow-SemiBold.ttf', 'OFL-Barlow.txt') { $p = Join-Path $look $f; $b = Get-Inside $f; if (-not (Test-Path -LiteralPath $p) -or (Get-Item -LiteralPath $p).Length -ne $b.Length) { [IO.File]::WriteAllBytes($p, $b) } }
        $w.FontFamily = New-Object Windows.Media.FontFamily([uri]"$look\", './#Barlow, Segoe UI')
        $w.Icon = [Windows.Media.Imaging.BitmapFrame]::Create((New-Object IO.MemoryStream(, (Get-Inside 'nocat.ico'))), 'None', 'OnLoad')
    } catch { $w.FontFamily = 'Segoe UI' }
    if ($env:NM_AT) { $w.WindowStartupLocation = 'Manual'; $w.Left, $w.Top = $env:NM_AT.Split(',') | ForEach-Object { [double]$_ }; $w.ShowActivated = $false }   # for tests: out of sight
    $S.Line = 'Looking for launchers on this PC'
    $w.Add_MouseLeftButtonDown({ try { $Ui.Win.DragMove() } catch { } })
    $Ui.X.Add_Click({ $Ui.Win.Close() }); $Ui.Min.Add_Click({ $Ui.Win.WindowState = 'Minimized' })
    # The work happens beside the window, so the window always answers.
    $rs = [runspacefactory]::CreateRunspace(); $rs.ApartmentState = 'STA'; $rs.ThreadOptions = 'ReuseThread'; $rs.Open()
    $rs.SessionStateProxy.SetVariable('S', $S); $rs.SessionStateProxy.SetVariable('Role', 'work'); $rs.SessionStateProxy.SetVariable('Code', $code)
    $ps = [powershell]::Create(); $ps.Runspace = $rs; [void]$ps.AddScript('Invoke-Expression $Code')
    $t = New-Object Windows.Threading.DispatcherTimer; $t.Interval = [TimeSpan]::FromMilliseconds(33)
    $t.Add_Tick({
        $Ui.Tick++
        if ($S.Ask) { $q = $S.Ask; $S.Ask = $null; Show-Ask $q }
        elseif (-not $Ui.Asking) { if ($Ui.Line.Text -ne $S.Line) { $Ui.Line.Text = $S.Line }; if ($Ui.Note.Text -ne $S.Note) { $Ui.Note.Text = $S.Note; $Ui.Note.Visibility = $(if ($S.Note) { 'Visible' } else { 'Collapsed' }) } }
        $d = $S.Percent - $Ui.Bar1; if ($d -lt 0) { $Ui.Bar1 = [double]$S.Percent } elseif ($d -gt 0.05) { $Ui.Bar1 += [Math]::Max(0.3, $d * 0.25); if ($Ui.Bar1 -gt $S.Percent) { $Ui.Bar1 = [double]$S.Percent } }
        $Ui.Bar.Width = $Ui.Root.ActualWidth * $Ui.Bar1 / 100
        $c = $(if ($Ui.Bar1 -gt 78) { '#5F30CC' } else { '#1B1826' }); if ("$($Ui.Legs.Tag)" -ne $c) { $Ui.Legs.Fill = $c; $Ui.Legs.Tag = $c }
        $x = '{0:0}%' -f $Ui.Bar1; if ($Ui.Percent.Text -ne $x) { $Ui.Percent.Text = $x }; if ($Ui.Detail.Text -ne $S.Detail) { $Ui.Detail.Text = $S.Detail }
        $l = 1.0; if ($S.Mood -eq 'failed') { $l = 0.45 } elseif ($Ui.Tick % 140 -lt 4) { $l = 0.08 }; if ($Ui.Lid.ScaleY -ne $l) { $Ui.Lid.ScaleY = $l }
        if ($S.Finished) { $Ui.Win.Close() }
    })
    $h = $ps.BeginInvoke(); $t.Start(); [void]$w.ShowDialog(); $t.Stop()
    if (-not $S.Finished) {
        # Closed while files were being changed: that is finished or put back first, never left halfway.
        $S.Closing = $true; $until = (Get-Date).AddSeconds(120); while ($S.Busy -and -not $S.Finished -and (Get-Date) -lt $until) { Start-Sleep -Milliseconds 100 }
    }
}

if ($Role -eq 'work') { try { $S.Result = Start-Work } catch { Write-Log "broke: $($_.Exception.Message)" } finally { $S.Finished = $true }; return }
if ($env:NM_SELFTEST) { Add-Type -AssemblyName PresentationFramework, PresentationCore, WindowsBase; [void][Windows.Markup.XamlReader]::Parse($Xaml); [void](Get-Inside 'nocat.ico'); [void](Get-Inside 'ViceHook.dll'); Find-News; if (-not $script:Lists.Count) { throw 'no menu is known' }; Write-Host 'selftest ok'; exit 0 }
Write-Log "opened, installer $Build"
$S = $null
if (-not $Quiet -and -not $env:NM_CONSOLE) {
    $S = [hashtable]::Synchronized(@{ Line = ''; Note = ''; Detail = ''; Percent = 0.0; Ask = $null; Answer = $null; Got = (New-Object Threading.AutoResetEvent $false); Finished = $false; Busy = $false; Closing = $false; Result = ''; Mood = 'calm' })
    try {
        if ($env:NM_NOWINDOW) { throw 'no window' }
        $t = [IO.File]::ReadAllText($env:NC_SELF); Show-Window $t.Substring($t.LastIndexOf('#PS' + 'START')); [Environment]::Exit(0)
    } catch {
        # No window on this PC: the plain console does the same.
        Write-Log "no window: $($_.Exception.Message)"; $env:NM_CONSOLE = '1'; Start-Process $env:ComSpec -ArgumentList ('/d /s /c ""' + $env:NC_SELF + '""'); [Environment]::Exit(0)
    }
}
$r = Start-Work
if ($r -eq 'done') { exit 0 }
exit 1
