# Finds every older OpenTTD, JGR's Patchpack and PX patch on this computer, also a broken one, and takes it away.
# Start it with REMOVE-OLD.cmd. It may be stopped and started again at any time.
#
# It searches first and changes nothing. It shows what it found and asks. Then:
#   - program folders and data folders are MOVED into a folder "OpenTTD-old-<date>" on the same drive. Nothing in them is
#     deleted: saved games of many years may lie there. You delete that folder yourself, when you are sure.
#   - entries in the list of installed apps, shortcuts and firewall rules are removed. A copy of the entries is kept there too.
#   - the new game stays as it is, wherever it lies: every folder with openttd-together.exe in it, or openttd-repaired.exe, as it was called up to version 3.1.
# For an update it is not needed: it has to run once, before the first installation, and only where there was an older OpenTTD.
# It does not touch Transport Tycoon Deluxe, TTDPatch, OpenRCT2, OpenLoco or anything else.
#
# Why no old uninstaller is started: read in the sources of all of them (0.3.4 to 16.0), they do nothing more than remove their own
# files, one entry in the registry and their shortcuts, and a broken one does not even do that.
#
# Written for Windows PowerShell 5.1, which every Windows 10 and 11 has. Plain ASCII, so that no version reads it wrongly.
param(
    [string]$New = 'C:\Games\OpenTTD-PX',   # the new game; it stays
    [switch]$ListOnly,                       # shows what is there and changes nothing
    [string[]]$Search = @(),                 # search only these folders instead of all drives
    [string]$Stay = '?',                     # for a run without questions: the numbers that stay, 0 for none
    [string]$Answer = '?',                   # for a run without questions: REMOVE
    [string]$Machine = ''                    # used by the script itself, for the part that needs an administrator
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$me = $MyInvocation.MyCommand.Path
$day = (Get-Date).ToString('yyyy-MM-dd')
$mark = 'moved-here-by-REMOVE-OLD.txt'

function Say([string]$text, [string]$colour = 'Gray') { Write-Host (' ' + $text) -ForegroundColor $colour }
function Size([double]$n) { if ($n -ge 1GB) { return ('{0:0.0} GB' -f ($n / 1GB)) }; if ($n -ge 1MB) { return ('{0:0} MB' -f ($n / 1MB)) }; return ('{0:0} KB' -f [Math]::Max(1, $n / 1KB)) }
function Stop-Here([string[]]$lines) {
    Write-Host ''
    foreach ($line in $lines) { Say $line 'Yellow' }
    exit 1
}

# ---- What a path is
function Full-Path([string]$path) {
    # A full path without a slash at its end, or nothing.
    if ([string]::IsNullOrWhiteSpace($path)) { return '' }
    $path = $path.Trim().Trim('"').Trim()
    if ($path -notmatch '^[A-Za-z]:[\\/]') { return '' }
    try { $full = [IO.Path]::GetFullPath($path) } catch { return '' }
    if ($full.Length -gt 3) { $full = $full.TrimEnd('\', '/') }
    return $full
}
function Same([string]$a, [string]$b) { return ($a -ne '' -and $a -ieq $b) }
function Inside([string]$path, [string]$folder) { return ($folder -ne '' -and ($path -ieq $folder -or $path.StartsWith($folder.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase))) }
function Known([string]$name) { try { return (Full-Path ([Environment]::GetFolderPath($name))) } catch { return '' } }
function Is-Link([string]$path) { try { return (([IO.File]::GetAttributes($path) -band [IO.FileAttributes]::ReparsePoint) -ne 0 -and -not (In-Cloud $path)) } catch { return $true } }
$clouds = @(@($env:OneDrive, $env:OneDriveConsumer, $env:OneDriveCommercial) | ForEach-Object { Full-Path $_ } | Where-Object { $_ -ne '' } | Select-Object -Unique)
function In-Cloud([string]$path) { foreach ($c in $clouds) { if (Inside $path $c) { return $true } }; return $false }
$New = Full-Path $New
if ($New -eq '') { Stop-Here @('The folder of the new game must be a full path, for example C:\Games\OpenTTD-PX.') }
$news = @($New)              # and, if somebody put it elsewhere, the place its shortcut leads to; filled below
function Is-New([string]$path) { foreach ($n in $news) { if (Inside $path $n) { return $true } }; return $false }
$shared = @('Windows', 'System', 'SystemX86', 'ProgramFiles', 'ProgramFilesX86', 'CommonProgramFiles', 'CommonProgramFilesX86', 'CommonApplicationData', 'UserProfile', 'Desktop', 'CommonDesktopDirectory', 'MyDocuments', 'CommonDocuments',
    'MyMusic', 'MyPictures', 'MyVideos', 'ApplicationData', 'LocalApplicationData', 'StartMenu', 'CommonStartMenu', 'Programs', 'CommonPrograms' | ForEach-Object { Known $_ })
$shared += @($env:ProgramW6432, $env:PUBLIC, $env:SystemDrive, ($env:USERPROFILE + '\Downloads'), ($env:USERPROFILE + '\Documents'), ($env:USERPROFILE + '\Desktop'), ($env:PUBLIC + '\Documents'), ($env:SystemDrive + '\Users'), ($env:SystemDrive + '\Games')) | ForEach-Object { Full-Path $_ }
$shared += $clouds
$shared = @($shared | Where-Object { $_ -ne '' } | Select-Object -Unique)
function Why-Not([string]$path) {
    # A reason why a folder must not be moved as a whole, or nothing. Every folder passes here before it is moved.
    if ($path -eq '') { return 'it has no full path' }
    if ($path.Length -le 3) { return 'it is a whole drive' }
    foreach ($s in $shared) { if (Inside $s $path) { return 'the game lies directly in a folder that holds other things too' } }
    foreach ($n in $news) { if ((Inside $path $n) -or (Inside $n $path)) { return 'the new game lies there' } }
    if ((Inside $here $path)) { return 'this tool itself lies in it' }
    if (-not (Test-Path -LiteralPath $path -PathType Container)) { return 'it is not there' }
    if (Is-Link $path) { return 'link' }
    $other = @(Others-In $path)
    if ($other.Count -gt 0) { return ('other things lie in it too: ' + (($other | Select-Object -First 3) -join ', ')) }
    return ''
}

# ---- What belongs to OpenTTD
$ownfolders = 'ai baseset blueprint content_download data docs game gm lang lib licenses media newgrf objects orderlist save scenario screenshot scripts share social_integration'.Split(' ')
$ownfiles = '^(openttd.*|strgen.*|uninstall.*|copying.*|contributing.*|credits.*|license.*|readme.*|changelog.*|jgrpp.*|known-bugs.*|multiplayer.*|docs.*|crash.*|desync.*|desktop\.ini|thumbs\.db|hs\.dat|screenshot.*|.*\.(cfg|cfg\.old|before|dll|grf|tar|obg|obs|obm|cat|gm|lng|hlp|sav|scn|ss[01]|sv[01]|scr|log|dmp|bak|pdb|key|lnk))$'
function Others-In([string]$path) {
    # What lies in a folder beside the things OpenTTD makes. A folder that carries the game's name is the game's own.
    if ([IO.Path]::GetFileName($path) -match 'openttd|open ttd|jgrpp|jgr.?patch|citymania|pxp') { return @() }
    $list = @()
    try {
        foreach ($d in [IO.Directory]::GetDirectories($path)) { $n = [IO.Path]::GetFileName($d); if ($ownfolders -notcontains $n) { $list += $n } }
        $files = @()
        foreach ($f in [IO.Directory]::GetFiles($path)) { $n = [IO.Path]::GetFileName($f); if ($n -notmatch $ownfiles) { $files += $n } }
        if ($files.Count -gt 0) { $list += $files }
    } catch { $list += 'something that I may not read' }
    return $list
}
function Programs-In([string]$path) {
    # Programs that call themselves OpenTTD; JGR's Patchpack, the PX patch and others do that too.
    $list = @()
    try { $names = [IO.Directory]::GetFiles($path, 'openttd*.exe') } catch { return @() }
    foreach ($exe in $names) {
        $v = $null
        try { $v = [Diagnostics.FileVersionInfo]::GetVersionInfo($exe) } catch { $v = $null }
        if ($null -ne $v -and "$($v.ProductName)".Trim() -eq 'OpenTTD') { $list += [pscustomobject]@{ path = $exe; version = "$($v.ProductVersion)".Trim() } }
        elseif ([IO.File]::Exists((Join-Path $path 'lang\english.lng'))) { $list += [pscustomobject]@{ path = $exe; version = '' } }
    }
    return $list
}
function Is-Program-Folder([string]$path) {
    if (@(Programs-In $path).Count -gt 0) { return $true }
    # PortableApps keeps the program two folders down and the settings beside it; the whole of it belongs together.
    if ([IO.Path]::GetFileName($path) -ieq 'OpenTTDPortable') { foreach ($n in 'App\OpenTTD', 'Data\OpenTTD') { if ([IO.Directory]::Exists((Join-Path $path $n))) { return $true } } }
    # A broken one: its language files are there, and one of the folders with its graphics or its settings.
    if (-not [IO.File]::Exists((Join-Path $path 'lang\english.lng'))) { return $false }
    foreach ($n in 'baseset', 'data', 'ai', 'game') { if ([IO.Directory]::Exists((Join-Path $path $n))) { return $true } }
    return ([IO.File]::Exists((Join-Path $path 'openttd.cfg')))
}
function Is-Data-Folder([string]$path) {
    if ([IO.File]::Exists((Join-Path $path 'openttd.cfg'))) { return $true }
    if ([IO.Path]::GetFileName($path) -ine 'OpenTTD') { return $false }
    foreach ($n in 'content_download', 'newgrf', 'save', 'baseset', 'scenario', 'ai', 'game', 'data', 'screenshot') { if ([IO.Directory]::Exists((Join-Path $path $n))) { return $true } }
    return $false
}
function Is-Our-Package([string]$path) { return ([IO.File]::Exists((Join-Path $path 'install.ps1')) -and [IO.File]::Exists((Join-Path $path 'sources.csv'))) }
function Is-Moved([string]$path) { return ([IO.File]::Exists((Join-Path $path $mark))) }
function Measure-Folder([string]$path) {
    # Size, saved games and the day of the newest one. Follows no links.
    $r = [pscustomobject]@{ bytes = [long]0; saves = 0; newest = [datetime]::MinValue; closed = 0 }
    $todo = New-Object Collections.Generic.Stack[string]
    $todo.Push($path)
    while ($todo.Count -gt 0) {
        $d = $todo.Pop()
        try {
            foreach ($f in (New-Object IO.DirectoryInfo ($d)).EnumerateFiles()) {
                $r.bytes += $f.Length
                if ($f.Extension -match '^\.(sav|scn|sv0|ss0|sv1|ss1)$') { $r.saves++; if ($f.LastWriteTime -gt $r.newest) { $r.newest = $f.LastWriteTime } }
            }
            foreach ($s in [IO.Directory]::EnumerateDirectories($d)) { if (-not (Is-Link $s)) { $todo.Push($s) } }
        } catch { $r.closed++ }
    }
    return $r
}

# ---- The registry: only these names, never anything that merely looks like them
$roots = @('HKCU:\Software', 'HKLM:\SOFTWARE', 'HKLM:\SOFTWARE\WOW6432Node')
$names = @('OpenTTD', 'OpenTTD-JGRPP', 'OpenTTD-px-patch')
$vendors = @('OpenTTD', 'OpenTTD (JGRPP)', 'OpenTTD (px-patch)')
function Find-Entries {
    $list = @()
    foreach ($root in $roots) {
        foreach ($n in $names) {
            $key = $root + '\Microsoft\Windows\CurrentVersion\Uninstall\' + $n
            if (-not (Test-Path -LiteralPath $key)) { continue }
            $p = Get-ItemProperty -LiteralPath $key
            $folder = Full-Path ("$($p.'Install Folder')")
            if ($folder -eq '' -and "$($p.UninstallString)" -match '^\s*"?([A-Za-z]:\\[^"]*)\\[^\\"]+\.exe') { $folder = Full-Path $Matches[1] }
            $list += [pscustomobject]@{ key = $key; name = "$($p.DisplayName) $($p.DisplayVersion)".Trim(); folder = $folder }
        }
        foreach ($n in $vendors) {
            $key = $root + '\' + $n
            if (-not (Test-Path -LiteralPath $key)) { continue }
            foreach ($sub in @(Get-ChildItem -LiteralPath $key)) { $list += [pscustomobject]@{ key = $key; name = 'where it was installed'; folder = (Full-Path ("$($sub.GetValue(''))")) } }
            if (@(Get-ChildItem -LiteralPath $key).Count -eq 0) { $list += [pscustomobject]@{ key = $key; name = 'an empty rest'; folder = '' } }
        }
    }
    return $list
}
function Is-Machine-Key([string]$key) { return ($key.StartsWith('HKLM:')) }
function Is-Our-Key([string]$key) {
    foreach ($root in $roots) {
        foreach ($n in $names) { if ($key -ieq ($root + '\Microsoft\Windows\CurrentVersion\Uninstall\' + $n)) { return $true } }
        foreach ($n in $vendors) { if ($key -ieq ($root + '\' + $n)) { return $true } }
    }
    return $false
}

# ---- Shortcuts and firewall rules
function Link-Places([bool]$all) {
    if ($all) { return @((Known 'CommonDesktopDirectory'), (Known 'CommonPrograms')) }
    $a = Known 'ApplicationData'
    return @((Known 'Desktop'), (Known 'Programs'), $(if ($a -ne '') { $a + '\Microsoft\Internet Explorer\Quick Launch' } else { '' }))
}
$newnames = @('openttd-together.exe', 'openttd-repaired.exe')
function Has-New([string]$folder) {
    # Our own program, under its name now or the one before.
    foreach ($name in $newnames) { if ([IO.File]::Exists([IO.Path]::Combine($folder, $name))) { return $true } }
    return $false
}
function Link-Target([string]$file) {
    # Where a shortcut leads, read from the file itself (Microsoft's description MS-SHLLINK), else asked of Windows.
    try { $b = [IO.File]::ReadAllBytes($file) } catch { return '' }
    if ($b.Length -lt 78 -or $b[0] -ne 0x4C) { return '' }
    $flags = [BitConverter]::ToUInt32($b, 20)
    $at = 76
    if (($flags -band 1) -ne 0) { $at += 2 + [BitConverter]::ToUInt16($b, 76) }
    if (($flags -band 2) -ne 0 -and $b.Length -ge $at + 28) {
        $begin = $at + [BitConverter]::ToInt32($b, $at + 16)
        $end = $begin
        while ($end -lt $b.Length -and $b[$end] -ne 0) { $end++ }
        if ($begin -gt $at -and $end -gt $begin) { $path = Full-Path ([Text.Encoding]::Default.GetString($b, $begin, $end - $begin)); if ($path -ne '') { return $path } }
    }
    try { $path = Full-Path ((New-Object -ComObject WScript.Shell).CreateShortcut($file).TargetPath); if ($path -ne '') { return $path } } catch { $null = $_ }
    foreach ($text in [Text.Encoding]::Unicode.GetString($b), [Text.Encoding]::Default.GetString($b)) { if ($text -match '[A-Za-z]:\\[^\x00-\x1F"<>|*?]*\\openttd[^\x00-\x1F"<>|*?\\]*\.exe') { return (Full-Path $Matches[0]) } }
    return ''
}
function Files-Below([string]$start, [string]$pattern) {
    # Like Get-ChildItem -Recurse, which in 5.1 also walks through links into other places. This does not.
    $list = @()
    $todo = New-Object Collections.Generic.Stack[string]
    $todo.Push($start)
    while ($todo.Count -gt 0) {
        $d = $todo.Pop()
        try {
            $list += [IO.Directory]::GetFiles($d, $pattern)
            foreach ($s in [IO.Directory]::GetDirectories($d)) { if (-not (Is-Link $s)) { $todo.Push($s) } }
        } catch { $null = $_ }
    }
    return $list
}
$ownlinks = '^(openttd[^\\]*\.exe|uninstall\.exe|readme[^\\]*|changelog[^\\]*|known-bugs[^\\]*|multiplayer[^\\]*|32bpp[^\\]*)$'
function Find-Links([bool]$all, [string[]]$folders, [string[]]$named) {
    # Shortcuts to an old game: to its program wherever it lay; to anything in its folder; and, where the folder is long gone, to
    # what the old installers made shortcuts for, in the folders the registry or the other shortcuts name.
    $seen = @()
    foreach ($place in (Link-Places $all)) {
        if ($place -eq '' -or -not (Test-Path -LiteralPath $place -PathType Container)) { continue }
        foreach ($file in @(Files-Below $place '*.lnk')) {
            $target = Link-Target $file
            if ($target -ne '' -and -not (Is-New $target)) { $seen += [pscustomobject]@{ path = $file; target = $target; program = ([IO.Path]::GetFileName($target) -match '^openttd.*\.exe$') } }
        }
    }
    $places = @(@($named) + @($seen | Where-Object { $_.program } | ForEach-Object { [IO.Path]::GetDirectoryName($_.target) }) | Where-Object { "$_" -ne '' } | Select-Object -Unique)
    $rest = @()
    $programs = @()
    foreach ($l in $seen) {
        $hit = $l.program
        foreach ($f in $folders) { if (Inside $l.target $f) { $hit = $true } }
        if (-not $hit -and [IO.Path]::GetFileName($l.target) -match $ownlinks) { foreach ($f in $places) { if (Inside $l.target $f) { $hit = $true } } }
        if ($hit) { if ($l.program) { $programs += $l } else { $rest += $l } }
    }
    return ($rest + $programs)           # those to the program last: they tell a second run where the others belong
}
function Find-Rules {
    $list = @()
    $key = 'HKLM:\SYSTEM\CurrentControlSet\Services\SharedAccess\Parameters\FirewallPolicy\FirewallRules'
    if (-not (Test-Path -LiteralPath $key)) { return @() }
    $item = Get-Item -LiteralPath $key
    foreach ($n in $item.GetValueNames()) {
        if ("$($item.GetValue($n))" -match '\|App=([^|]+\\openttd[^|\\]*\.exe)\|') {
            $program = Full-Path ([Environment]::ExpandEnvironmentVariables($Matches[1]))
            if ($program -ne '' -and -not (Is-New $program)) { $list += [pscustomobject]@{ id = $n; program = $program } }
        }
    }
    return $list
}

# ---- Moving aside and removing
$script:trouble = @()
function Old-Folder([string]$path) {
    # Where a folder is moved to: the same drive, a place no OpenTTD looks at. Inside OneDrive it keeps its place and gets another name.
    if (In-Cloud $path) { $base = $path + '-old-' + $day }
    else {
        $top = [IO.Path]::GetPathRoot($path) + 'OpenTTD-old-' + $day
        if (-not (Test-Path -LiteralPath $top)) { $null = [IO.Directory]::CreateDirectory($top) }
        if (-not (Is-Moved $top)) { [IO.File]::WriteAllText((Join-Path $top $mark), "Moved here by REMOVE-OLD.cmd on $day. Old saved games are in the folders beside this file.`r`nDelete this whole folder when you are sure that you need nothing of it.`r`n") }
        $base = Join-Path $top ((($path.Substring(3)) -replace '[\\/:]', ' - ').Trim())
    }
    $to = $base
    $i = 2
    while (Test-Path -LiteralPath $to) { $to = '{0} ({1})' -f $base, $i; $i++ }
    return $to
}
function Move-Aside([string]$path) {
    $why = Why-Not $path
    if ($why -ne '') { $script:trouble += ('{0}: left, because {1}' -f $path, $why); return '' }
    if (-not ((Is-Program-Folder $path) -or (Is-Data-Folder $path))) { $script:trouble += ($path + ': left, because it does not look like OpenTTD any more'); return '' }
    foreach ($try in 1..3) {
        try {
            $to = Old-Folder $path
            [IO.Directory]::Move($path, $to)         # on one drive this is one step: done as a whole or not at all
            if (In-Cloud $to) { [IO.File]::WriteAllText((Join-Path $to $mark), "Renamed by REMOVE-OLD.cmd on $day.`r`n") }
            return $to
        } catch { $err = $_.Exception; while ($null -ne $err.InnerException) { $err = $err.InnerException }; Start-Sleep -Seconds 1 }
    }
    $script:trouble += ('{0}: could not be moved ({1})' -f $path, $err.Message)
    return ''
}
function Remove-Entry([string]$key) {
    if (-not (Is-Our-Key $key)) { return }
    if (-not (Test-Path -LiteralPath $key)) { return }
    $file = ''
    try {
        $top = $env:SystemDrive + '\OpenTTD-old-' + $day
        if (-not (Test-Path -LiteralPath $top)) { $null = [IO.Directory]::CreateDirectory($top); [IO.File]::WriteAllText((Join-Path $top $mark), "Moved here by REMOVE-OLD.cmd on $day.`r`n") }
        $i = 1
        while (Test-Path -LiteralPath (Join-Path $top "registry-$i.reg")) { $i++ }
        $file = Join-Path $top "registry-$i.reg"
        $words = 'export "{0}" "{1}" /y' -f $key.Replace('HKLM:', 'HKLM').Replace('HKCU:', 'HKCU'), $file
        $null = Start-Process -FilePath 'reg.exe' -ArgumentList $words -Wait -WindowStyle Hidden
    } catch { $null = $_ }
    if ($file -eq '' -or -not (Test-Path -LiteralPath $file)) { $script:trouble += ('{0}: left, because no copy of it could be written' -f $key); return }
    try { Remove-Item -LiteralPath $key -Recurse -Force; Say ('        entry removed: ' + $key) }
    catch { $script:trouble += ('{0}: could not be removed ({1})' -f $key, $_.Exception.Message) }
}
function Remove-Link([string]$path) {
    try {
        [IO.File]::SetAttributes($path, [IO.FileAttributes]::Normal)
        [IO.File]::Delete($path)
        Say ('        shortcut removed: ' + $path)
        # Its folder in the start menu goes too, when it was the last thing in it and the folder is OpenTTD's own.
        $dir = [IO.Path]::GetDirectoryName($path)
        while ([IO.Path]::GetFileName($dir) -match '^(OpenTTD.*|Docs|Scripts)$' -and [IO.Directory]::GetFileSystemEntries($dir).Length -eq 0) { [IO.Directory]::Delete($dir); $dir = [IO.Path]::GetDirectoryName($dir) }
    } catch { $script:trouble += ('{0}: could not be removed ({1})' -f $path, $_.Exception.Message) }
}
function Remove-Rule($rule) {
    try { Remove-NetFirewallRule -Name $rule.id; Say ('        firewall rule removed: ' + $rule.program) }
    catch { $script:trouble += ('Firewall rule for {0}: could not be removed ({1})' -f $rule.program, $_.Exception.Message) }
}
function Stays([string]$path, $list) {
    # Does this belong to something that stays? Of a folder with other things in it only what lies directly there.
    foreach ($s in @($list)) {
        $p = Full-Path "$($s.path)"
        if ($p -eq '') { continue }
        if ($s.only) { if (([IO.Path]::GetDirectoryName($path) -ieq $p) -or $path -ieq $p) { return $true } } elseif (Inside $path $p) { return $true }
    }
    return $false
}
function Is-Admin {
    try { return (New-Object Security.Principal.WindowsPrincipal ([Security.Principal.WindowsIdentity]::GetCurrent())).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator) } catch { return $false }
}
function Do-Machine-Part($plan) {
    # Everything that belongs to all users of the computer. What the plan names is looked at once more before it is touched.
    # The entries go last: when this is stopped in the middle, they still tell the next run where the game was.
    $gone = @(@($plan.gone) | ForEach-Object { Full-Path "$_" } | Where-Object { $_ -ne '' })
    $named = @(@($plan.named) | ForEach-Object { Full-Path "$_" } | Where-Object { $_ -ne '' })
    foreach ($link in @(Find-Links $true $gone $named)) { if (-not (Stays $link.target $plan.stay)) { Remove-Link $link.path } }
    foreach ($rule in @(Find-Rules)) { if (-not (Stays $rule.program $plan.stay)) { Remove-Rule $rule } }
    foreach ($path in @($plan.folders)) { if ("$path" -eq '') { continue }; $to = Move-Aside (Full-Path "$path"); if ($to -ne '') { Say ('        moved: {0}' -f $path); Say ('           to: {0}' -f $to) } }
    foreach ($key in @($plan.keys)) { if ("$key" -ne '' -and (Is-Machine-Key "$key")) { Remove-Entry "$key" } }
}

if ([string]$ExecutionContext.SessionState.LanguageMode -ne 'FullLanguage') {
    Stop-Here @('Windows allows this script only a part of what it needs. Most often this is Smart App Control.', 'Turn it off as the page says, then start REMOVE-OLD.cmd again. Or remove the old games by hand, as the page says.')
}
if ($env:OS -ne 'Windows_NT') { Stop-Here @('This tool is for Windows.') }
if ([Environment]::Is64BitOperatingSystem -and -not [Environment]::Is64BitProcess) { Stop-Here @('Start this tool with REMOVE-OLD.cmd: the 32-bit PowerShell does not see everything.') }

# ---- The part for an administrator, in a window of its own
if ($Machine -ne '') {
    Say 'The part that needs an administrator' 'White'
    $plan = [IO.File]::ReadAllText($Machine) | ConvertFrom-Json
    $news = @(@($New) + @(@($plan.news) | ForEach-Object { Full-Path "$_" }) | Where-Object { $_ -ne '' } | Select-Object -Unique)
    Do-Machine-Part $plan
    if ($script:trouble.Count -gt 0) { foreach ($t in $script:trouble) { Say $t 'Yellow' }; Start-Sleep -Seconds 6; exit 1 }
    Start-Sleep -Seconds 2
    exit 0
}

Write-Host ''
Say 'Looking for older OpenTTD games' 'White'
Say 'Nothing is changed before you say so.'
Write-Host ''

# ---- 1. Search
$found = New-Object Collections.Generic.List[object]
$seen = @{}
$script:folders = 0
$script:closed = 0
$package = Full-Path (Split-Path -Parent $here)
function Add-Folder([string]$path) {
    $path = Full-Path $path
    if ($path -match '^(.*\\OpenTTDPortable)\\') { $path = $Matches[1] }
    if ($path -ne '' -and (Has-New $path)) { $script:news = @(@($script:news) + $path | Select-Object -Unique); return }
    if ($path -eq '' -or $seen.ContainsKey($path.ToLowerInvariant()) -or (Is-New $path) -or -not (Test-Path -LiteralPath $path -PathType Container)) { return }
    $program = Is-Program-Folder $path
    if (-not ($program -or (Is-Data-Folder $path))) { return }
    if ((Is-Our-Package $path) -or (Is-Moved $path)) { return }
    foreach ($k in $found.ToArray()) { if ($k.kind -eq 'folder' -and $k.why -eq '' -and (Inside $path $k.path)) { return } }       # already inside one that goes as a whole
    $seen[$path.ToLowerInvariant()] = $true
    $by = ''
    if ($path -match '\\steamapps\\common\\') { $by = 'Steam' }
    elseif (@([IO.Directory]::GetFiles($path, 'goggame-*.info')).Count -gt 0) { $by = 'GOG' }
    elseif ($path -match '\\scoop\\apps\\') { $by = 'Scoop' }
    $why = $(if ($by -ne '') { '' } else { Why-Not $path })
    $m = Measure-Folder $path
    $inside = $(if ([IO.Path]::GetFileName($path) -ieq 'OpenTTDPortable') { Join-Path $path 'App\OpenTTD' } else { $path })
    $programs = @(Programs-In $inside)
    $version = ''
    foreach ($q in $programs) { if ($version -eq '') { $version = $q.version } }
    $what = $(if ($programs.Count -gt 0 -and $version -ne '') { 'the game, version ' + $version } elseif ($programs.Count -gt 0) { 'the game' } elseif ($program) { 'a broken game: its program is missing' } else { 'settings, saved games and graphics sets' })
    # A folder that goes as a whole takes the entries for what lies in it with it. One that does not go hides nothing.
    if ($why -eq '') { for ($i = $found.Count - 1; $i -ge 0; $i--) { if ($found[$i].kind -eq 'folder' -and $found[$i].by -eq $by -and (Inside $found[$i].path $path)) { $found.RemoveAt($i) } } }
    $found.Add([pscustomobject]@{ kind = 'folder'; path = $path; what = $what; by = $by; bytes = $m.bytes; saves = $m.saves; newest = $m.newest; why = $why; number = 0 })
}
function Walk([string]$start) {
    $todo = New-Object Collections.Generic.Stack[string]
    $todo.Push($start)
    $skip = @((Known 'Windows'), ($env:SystemDrive + '\Windows.old'), ($env:SystemDrive + '\$Recycle.Bin')) | ForEach-Object { $_.ToLowerInvariant() }
    $clock = [Diagnostics.Stopwatch]::StartNew()
    while ($todo.Count -gt 0) {
        $d = $todo.Pop()
        $script:folders++
        if ($clock.ElapsedMilliseconds -gt 2000) { $clock.Restart(); Write-Host ("`r        {0:N0} folders ...   " -f $script:folders) -NoNewline }
        try {
            if (Has-New $d) { $script:news = @(@($script:news) + (Full-Path $d) | Select-Object -Unique); continue }      # the new game, or its package
            if ([IO.Directory]::GetFiles($d, 'openttd*').Length -gt 0) { Add-Folder $d }
            foreach ($s in [IO.Directory]::GetDirectories($d)) {
                $n = [IO.Path]::GetFileName($s)
                if ($n -eq 'lang' -and [IO.File]::Exists($s + '\english.lng')) { Add-Folder $d; continue }
                if ($n -eq 'WindowsApps' -or $n -eq 'System Volume Information' -or $n -eq '$Recycle.Bin' -or $n -eq 'FileHistory' -or $n -eq 'WindowsImageBackup' -or $skip -contains $s.ToLowerInvariant()) { continue }
                if ((Is-New $s) -or (Is-Link $s) -or (Is-Moved $s)) { continue }
                if ($n -eq 'OpenTTD' -or $n -eq 'OpenTTDPortable') { Add-Folder $s }      # also one that an old uninstaller left half empty
                $todo.Push($s)
            }
        } catch { $script:closed++ }
    }
}
Say '1 of 3  Searching' 'White'
foreach ($place in @((Known 'Desktop'), (Known 'Programs'))) {
    if ($place -eq '') { continue }
    foreach ($name in 'OpenTTD-Together.lnk', 'OpenTTD Together.lnk', 'OpenTTD PX.lnk') {
        $link = $place + '\' + $name
        if (Test-Path -LiteralPath $link) { $t = Link-Target $link; if ($t -ne '' -and $newnames -contains [IO.Path]::GetFileName($t) -and [IO.File]::Exists($t)) { $news = @(@($news) + [IO.Path]::GetDirectoryName($t) | Select-Object -Unique) } }
    }
}
$there = @($news | Where-Object { Has-New $_ })
if ($there.Count -gt 0 -and $Answer -eq '?' -and -not $ListOnly) {
    Write-Host ''
    Say ('The new game is already here:  ' + $there[0]) 'White'
    Say 'For an UPDATE you do not need this tool. Close this window and start INSTALL.cmd: it adds only what is new.' 'Yellow'
    Say 'This tool only takes away older games, and it has to run once at most. The new game stays in any case.'
    if ((Read-Host '  Search for older games anyway? Type Y for yes, or just press Enter to stop') -notmatch '^[yY]') { Write-Host ''; Say 'Nothing was changed.'; exit 0 }
    Write-Host ''
}
$entries = @(Find-Entries)
foreach ($e in $entries) { if ($e.folder -ne '') { Add-Folder $e.folder } }
foreach ($place in @((Known 'MyDocuments'), (Known 'CommonDocuments'), (Full-Path ($env:USERPROFILE + '\Documents')), (Full-Path ($env:PUBLIC + '\Documents'))) + $clouds) { if ($place -ne '') { Add-Folder ($place + '\OpenTTD') } }
foreach ($c in $clouds) { foreach ($s in @(Get-ChildItem -LiteralPath $c -Directory -ErrorAction SilentlyContinue)) { Add-Folder ($s.FullName + '\OpenTTD') } }
foreach ($p in 'Program Files (x86)', 'Program Files') { $l = Known 'LocalApplicationData'; if ($l -ne '') { Add-Folder ($l + '\VirtualStore\' + $p + '\OpenTTD') } }
$drives = @()
if ($Search.Count -gt 0) { $drives = @($Search | ForEach-Object { Full-Path $_ } | Where-Object { $_ -ne '' }) }
else { foreach ($d in [IO.DriveInfo]::GetDrives()) { if ($d.IsReady -and ($d.DriveType -eq 'Fixed' -or $d.DriveType -eq 'Removable')) { $drives += $d.RootDirectory.FullName } } }
Say ('        ' + ($drives -join '  ') + '   This takes a few minutes.')
foreach ($d in $drives) { Walk $d }
Write-Host ("`r        {0:N0} folders looked at          " -f $script:folders)
$packages = @()
foreach ($n in '57420OpenTTDDevelopers.OpenTTDofficial', '33958RetroAppX.OpenTTD-TransportTycoon') { try { $packages += @(Get-AppxPackage -Name $n) } catch { $null = $_ } }
$named = @($entries | ForEach-Object { $_.folder } | Where-Object { $_ -ne '' } | Select-Object -Unique)
$go = @($found.ToArray() | Where-Object { $_.by -eq '' -and $_.why -eq '' })
$byhand = @($found.ToArray() | Where-Object { $_.by -ne '' -or $_.why -ne '' })
$holds = @($byhand | ForEach-Object { [pscustomobject]@{ path = $_.path; only = ($_.why -ne '') } })
$paths = @($go | ForEach-Object { $_.path })
$links = @((@(Find-Links $false $paths $named) + @(Find-Links $true $paths $named)) | Where-Object { -not (Stays $_.target $holds) })
$rules = @(Find-Rules | Where-Object { -not (Stays $_.program $holds) })
$entries = @($entries | Where-Object { $_.folder -eq '' -or -not (Stays $_.folder $holds) })

# ---- 2. Show and ask
Write-Host ''
Say '2 of 3  This is what I found' 'White'
Write-Host ''
$number = 0
function Games($f) { if ($f.saves -gt 0) { return ('{0} saved games, the newest of {1:yyyy-MM-dd}' -f $f.saves, $f.newest) }; return 'no saved games' }
foreach ($f in $go) {
    $number++
    $f.number = $number
    Say ('  {0,2}  {1}' -f $number, $f.path) 'Cyan'
    Say ('      {0}; {1}; {2}' -f $f.what, (Size $f.bytes), (Games $f))
}
foreach ($p in $packages) { $number++; $go += [pscustomobject]@{ kind = 'store'; path = $p.PackageFullName; number = $number; name = $p.Name; family = "$($p.PackageFamilyName)" }; Say ('  {0,2}  {1}' -f $number, $p.Name) 'Cyan'; Say '      the game from the Microsoft Store; Windows uninstalls it' }
if ($entries.Count + $links.Count + $rules.Count -gt 0) {
    Write-Host ''
    Say '      What belongs to them, and goes with them:'
    foreach ($e in $entries) { Say ('      entry in the registry: {0} ({1})' -f $e.key, $e.name) }
    foreach ($l in $links) { Say ('      shortcut: ' + $l.path) }
    foreach ($r in $rules) { Say ('      firewall rule for ' + $r.program) }
}
if ($byhand.Count -gt 0) {
    Write-Host ''
    Say '      These you remove yourself:' 'Yellow'
    foreach ($f in $byhand) {
        Say ('      ' + $f.path) 'Yellow'
        if ($f.why -ne 'link') { Say ('         {0}; {1}; {2}' -f $f.what, (Size $f.bytes), (Games $f)) }
        $how = switch ($f.by) { 'Steam' { 'In Steam: Library, right-click OpenTTD, Manage, Uninstall.' } 'GOG' { 'In Windows: Settings, Apps, Installed apps, OpenTTD, Uninstall.' } 'Scoop' { 'In a terminal: scoop uninstall openttd (or openttd-jgrpp).' } default { '' } }
        if ($how -eq '' -and $f.why -eq 'link') { $how = 'This is only a link to a folder in another place. Delete the link itself. Do not open it to delete what is inside: that is the real folder.' }
        if ($how -eq '') { $how = 'I do not move it, because ' + $f.why + '. Take out by hand what is OpenTTD.' + $(if ($f.saves -gt 0) { ' First copy its folder "save" to a safe place.' } else { '' }) }
        Say ('         ' + $how) 'Yellow'
    }
}
$nothing = ($number -eq 0 -and $entries.Count + $links.Count + $rules.Count -eq 0)
if ($nothing -and $byhand.Count -eq 0) { Say '      Nothing. No older OpenTTD is on this computer.' 'Green' }
Write-Host ''
foreach ($n in $news) { if (Test-Path -LiteralPath $n) { Say ('      The new game stays: ' + $n) } }
Say '      Not searched: other Windows accounts on this computer that keep their folders closed, drives that are not plugged in,'
Say ('      and {0} folders that Windows does not let me read.' -f $script:closed)
if ($nothing) { exit $(if ($byhand.Count -gt 0) { 2 } else { 0 }) }
if ($ListOnly) { exit 2 }

Write-Host ''
$keep = @()
if ($number -gt 0) {
    if ($Stay -eq '?') {
        Say 'QUESTION 1. Do you want to KEEP one of these games? Then type its number, for example:  2' 'White'
        Say 'If everything shall go away, type nothing. Press Enter.' 'White'
        $Stay = Read-Host ' '
    }
    foreach ($w in ($Stay -split '[\s,;]+')) {
        if ($w -eq '' -or $w -eq '0') { continue }
        if ($w -notmatch '^\d+$' -or [int]$w -lt 1 -or [int]$w -gt $number) { Stop-Here @(('"{0}" is not a number of the list. Nothing was changed. Start again.' -f $w)) }
        $keep += [int]$w
    }
}
$kept = @($go | Where-Object { $keep -contains $_.number })
$go = @($go | Where-Object { $keep -notcontains $_.number })
$holds += @($kept | Where-Object { $_.kind -eq 'folder' } | ForEach-Object { [pscustomobject]@{ path = $_.path; only = $false } })
if ($Answer -eq '?') {
    Write-Host ''
    if ($go.Count -gt 0) { Say 'THIS GOES AWAY:' 'Yellow'; foreach ($f in $go) { Say ('  ' + $f.path) 'Yellow' } }
    if ($kept.Count -gt 0) { Say 'THIS STAYS:' 'Green'; foreach ($f in $kept) { Say ('  ' + $f.path) 'Green' } }
    Say 'Folders are moved aside, not deleted: your saved games stay in them. Entries, shortcuts and firewall rules are removed.'
    Write-Host ''
    Say 'QUESTION 2. Is this right? Then type REMOVE and press Enter. Anything else stops here, and nothing is changed.' 'White'
    $Answer = Read-Host ' '
}
if ($Answer.Trim() -ine 'REMOVE') { Say 'Stopped. Nothing was changed.' 'Yellow'; exit 3 }

# ---- 3. Do it
Write-Host ''
Say '3 of 3  Taking them away' 'White'
while (@(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like 'openttd*' }).Count -gt 0) {
    if ($PSBoundParameters.ContainsKey('Answer')) { Stop-Here @('OpenTTD is running. Close it first.') }
    Say 'OpenTTD is running. Save, close it, and press Enter.' 'Yellow'
    $null = Read-Host ' '
}
$moved = @()
$later = @()
$gone = @($go | Where-Object { $_.kind -eq 'folder' } | ForEach-Object { $_.path })
$keys = @($entries | Where-Object { $_.folder -eq '' -or -not (Stays $_.folder $holds) } | ForEach-Object { $_.key } | Select-Object -Unique)
$machineplaces = @((Known 'ProgramFiles'), (Known 'ProgramFilesX86'), (Full-Path $env:ProgramW6432), (Known 'CommonDocuments'), (Known 'CommonApplicationData')) | Where-Object { $_ -ne '' }
foreach ($l in @(Find-Links $false $gone $named)) { if (-not (Stays $l.target $holds)) { Remove-Link $l.path } }
foreach ($path in $gone) {
    if (@($machineplaces | Where-Object { Inside $path $_ }).Count -gt 0) { $later += $path; continue }
    $before = $script:trouble.Count
    $to = Move-Aside $path
    if ($to -ne '') { $moved += $to; Say ('        moved: {0}' -f $path); Say ('           to: {0}' -f $to) }
    elseif (Test-Path -LiteralPath $path) { $script:trouble = @($script:trouble | Select-Object -First $before); $later += $path }      # once more, as administrator
}
$plan = [pscustomobject]@{ folders = $later; keys = @($keys | Where-Object { Is-Machine-Key $_ }); gone = $gone; named = $named; stay = $holds; news = $news }
$all = @(Find-Links $true $gone $named | Where-Object { -not (Stays $_.target $holds) })
$allrules = @(Find-Rules | Where-Object { -not (Stays $_.program $holds) })
$refused = $false
if ($plan.folders.Count + $plan.keys.Count + $all.Count + $allrules.Count -gt 0) {
    if (Is-Admin) { Do-Machine-Part $plan }
    else {
        $file = Join-Path ([IO.Path]::GetTempPath()) ('openttd-old-' + [Guid]::NewGuid().ToString('N') + '.json')
        [IO.File]::WriteAllText($file, ($plan | ConvertTo-Json -Depth 4))
        $words = '-NoLogo -NoProfile -ExecutionPolicy Bypass -File "{0}" -New "{1}" -Machine "{2}"' -f $me, $New, $file
        foreach ($try in 1, 2) {
            Say '        Windows now asks for an administrator, for the part that belongs to all users. Click Yes.' 'White'
            $refused = $false
            try {
                $p = Start-Process -FilePath (Join-Path $PSHOME 'powershell.exe') -ArgumentList $words -Verb RunAs -PassThru -Wait
                if ($null -ne $p -and $p.ExitCode -ne 0) { $script:trouble += 'A part for the administrator was not done; see below what is left.' }
                break
            } catch {
                $err = $_.Exception
                while ($null -ne $err.InnerException) { $err = $err.InnerException }
                if ($err -is [ComponentModel.Win32Exception] -and $err.NativeErrorCode -ne 1223) { $script:trouble += ('The part for the administrator could not be started: ' + $err.Message); break }
                $refused = $true
                if ($try -eq 1) { Say 'You clicked No. Without Yes this part stays. Press Enter to be asked once more.' 'Yellow'; $null = Read-Host ' ' }
            }
        }
        if (Test-Path -LiteralPath $file) { [IO.File]::Delete($file) }
    }
}
foreach ($k in $keys) { if (-not (Is-Machine-Key $k)) { Remove-Entry $k } }
$stores = @($go | Where-Object { $_.kind -eq 'store' })
foreach ($f in $stores) {
    # Windows deletes the app's own folder with it. Saved games that lie there are copied out first.
    $own = $(if ($f.family -ne '' -and (Known 'LocalApplicationData') -ne '') { (Known 'LocalApplicationData') + '\Packages\' + $f.family } else { '' })
    try {
        if ($own -ne '' -and (Test-Path -LiteralPath $own)) {
            $saves = @(@(Files-Below $own '*.sav') + @(Files-Below $own '*.scn'))
            if ($saves.Count -gt 0) {
                $to = Old-Folder ($own + '-saved-games')
                $null = [IO.Directory]::CreateDirectory($to)
                foreach ($q in $saves) { $n = 1; $name = [IO.Path]::GetFileName($q); while (Test-Path -LiteralPath (Join-Path $to $name)) { $n++; $name = '{0} ({1}){2}' -f [IO.Path]::GetFileNameWithoutExtension($q), $n, [IO.Path]::GetExtension($q) }; [IO.File]::Copy($q, (Join-Path $to $name)) }
                $moved += $to
            }
        }
        Remove-AppxPackage -Package $f.path
        Say ('        uninstalled: ' + $f.name)
    } catch { $script:trouble += ('{0}: could not be uninstalled ({1})' -f $f.name, $_.Exception.Message) }
}

# ---- Look again. Only what is really gone counts.
$left = @()
foreach ($path in $gone) { if (Test-Path -LiteralPath $path) { $left += $path } }
foreach ($key in $keys) { if (Test-Path -LiteralPath $key) { $left += $key } }
foreach ($l in (@(Find-Links $false $gone $named) + @(Find-Links $true $gone $named))) { if (-not (Stays $l.target $holds)) { $left += $l.path } }
foreach ($r in @(Find-Rules)) { if (-not (Stays $r.program $holds)) { $left += ('firewall rule for ' + $r.program) } }
foreach ($f in $stores) { try { if (@(Get-AppxPackage -Name $f.name).Count -gt 0) { $left += ('from the Microsoft Store: ' + $f.name) } } catch { $null = $_ } }
Write-Host ''
foreach ($t in $script:trouble) { Say $t 'Yellow' }
$old = @()
foreach ($d in [IO.DriveInfo]::GetDrives()) { if ($d.IsReady) { $p = $d.RootDirectory.FullName + 'OpenTTD-old-' + $day; if (Test-Path -LiteralPath $p) { $old += $p } } }
$old += @($moved | Where-Object { In-Cloud $_ })
if ($left.Count -gt 0) {
    Say 'THESE ARE STILL THERE:' 'Red'
    foreach ($x in $left) { Say ('  ' + $x) 'Red' }
    if ($refused) { Say 'Start REMOVE-OLD.cmd again, and click Yes when Windows asks.' 'Yellow' } else { Say 'Restart the computer and start REMOVE-OLD.cmd again.' 'Yellow' }
} elseif ($kept.Count -eq 0 -and $byhand.Count -eq 0) { Say 'THE OLD GAMES ARE GONE.' 'Green' }
elseif ($go.Count -gt 0) { Say 'DONE. What you chose is gone.' 'Green' }
if ($kept.Count -gt 0) { Say 'You kept:' 'White'; foreach ($f in $kept) { Say ('  ' + $f.path) } }
if ($byhand.Count -gt 0) { Say 'Still there, for you to remove as said above:' 'Yellow'; foreach ($f in $byhand) { Say ('  ' + $f.path) 'Yellow' } }
if ($old.Count -gt 0) {
    Write-Host ''
    Say 'What was moved aside, with all old saved games, lies here:' 'White'
    foreach ($p in $old) { Say ('  ' + $p) 'Cyan' }
    Say 'When you are sure that you need nothing of it, delete it by hand. The new game does not look into it.'
}
exit $(if ($left.Count -gt 0) { 1 } else { 0 })
