# OpenTTD Together: puts the same game on every computer: OpenTTD with the PX patch, our repairs and icons, and 28 graphics sets.
# Start it with INSTALL.cmd. It may be stopped and started again at any time: what is right stays, the rest is fetched.
# Over an older package it does the same: your saved games and your settings stay, the settings get one new line.
# It asks where the game shall go. A game that is already there may stay or be moved to another drive or folder, with everything in it.
#
# From scratch or as an update: it looks for the game of an earlier package on all drives, also where somebody moved it by hand, and
# then adds only what is new. It never removes anything of an older game: that is REMOVE-OLD.cmd, needed once at most.
#
#   sources.csv   where every package comes from, its size and its SHA-256
#   files.csv     every file of the finished installation, its size and its SHA-256
#
# Written for Windows PowerShell 5.1, which every Windows 10 and 11 has. Plain ASCII, so that no version reads it wrongly.
param(
    [string]$Folder = '',    # where the game goes; without it the installer asks
    [switch]$CheckOnly,      # says what is right and what is not, and changes nothing
    [switch]$NoShortcut,
    [string[]]$Answer = @()  # for a run without questions: what would be typed, one after the other
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$slash = [string][IO.Path]::DirectorySeparatorChar

function Say([string]$text, [string]$colour = 'Gray') { Write-Host (' ' + $text) -ForegroundColor $colour }
function Size([double]$n) { if ($n -ge 1GB) { return ('{0:0.00} GB' -f ($n / 1GB)) }; if ($n -ge 1MB) { return ('{0:0.0} MB' -f ($n / 1MB)) }; return ('{0:0} KB' -f [Math]::Max(1, $n / 1KB)) }
function Target([string]$path) { return (Join-Path $Folder ($path.Replace('/', $slash))) }
function Fingerprint([string]$path) { return (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant() }
function Is-Right($file, [string]$path = '') {
    if ($path -eq '') { $path = Target $file.path }
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { return $false }
    if ((Get-Item -LiteralPath $path).Length -ne [long]$file.bytes) { return $false }
    return ((Fingerprint $path) -eq $file.sha256)
}
function Stop-Here([string[]]$lines) {
    Write-Host ''
    foreach ($line in $lines) { Say $line 'Yellow' }
    exit 1
}

Write-Host ''
Say 'OpenTTD Together, version @VERSION@ - the same game on every computer' 'White'
Write-Host ''

if ([string]$ExecutionContext.SessionState.LanguageMode -ne 'FullLanguage') {
    Stop-Here @('Windows allows this script only a part of what it needs. Most often this is Smart App Control.',
        'Turn it off as step 1 of the page says, then start INSTALL.cmd again.')
}
$sources = @(Import-Csv -LiteralPath (Join-Path $here 'sources.csv'))
$files = @(Import-Csv -LiteralPath (Join-Path $here 'files.csv'))
$windows = $env:OS -eq 'Windows_NT'
$program = 'openttd-together.exe'
$before = 'openttd-repaired.exe'                               # what it was called up to version 3.1

# ---- 1. This computer
Say '1 of 5  This computer' 'White'
$warnings = @()
if (-not [Environment]::Is64BitOperatingSystem) { Stop-Here @('This Windows is not a 64-bit one. The game needs that.') }
if ($windows) {
    $state = $null
    try { $state = (Get-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy' -Name 'VerifiedAndReputablePolicyState').VerifiedAndReputablePolicyState } catch { $state = $null }
    if ($state -eq 1) { $warnings += 'Smart App Control is ON. It will not let the game start.' }
    elseif ($state -eq 2) { $warnings += 'Smart App Control is in evaluation. Windows may switch it on later, and the game would stop starting.' }
    else { Say '        Smart App Control: off' }
}
if ($warnings.Count -gt 0) { $warnings += 'Turn it off: step 1 of the page.' }
foreach ($line in $warnings) { Say ('        ' + $line) 'Yellow' }


# ---- 2. Where the game goes
function Full-Path([string]$path) {
    # A full path without a slash at its end, or nothing.
    $path = $path.Trim().Trim('"').Trim()
    if ($windows -and $path -notmatch '^[A-Za-z]:[\\/]') { return '' }
    if ($path -eq '') { return '' }
    try { $full = [IO.Path]::GetFullPath($path) } catch { return '' }
    if ($full.Length -gt 3) { $full = $full.TrimEnd('\', '/') }
    return $full
}
function Inside([string]$path, [string]$place) { return ($place -ne '' -and ($path -ieq $place -or $path.StartsWith($place.TrimEnd('\', '/') + $slash, [StringComparison]::OrdinalIgnoreCase))) }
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
function Program-In([string]$path) {
    # The program in a folder, under its name now or the one before, or nothing.
    foreach ($name in $program, $before) { $file = [IO.Path]::Combine($path, $name); if ([IO.File]::Exists($file)) { return $file } }
    return ''
}
function Has-Game([string]$path) {
    # The program with its graphics beside it. The unpacked package has the program too, but not the graphics.
    return ($path -ne '' -and (Program-In $path) -ne '' -and [IO.Directory]::Exists([IO.Path]::Combine($path, 'baseset')))
}
$desktop = ''
if ($windows) { try { $desktop = [Environment]::GetFolderPath('Desktop') } catch { $desktop = '' } }
$shortcuts = @('OpenTTD Together.lnk', 'OpenTTD-Together.lnk', 'OpenTTD PX.lnk')      # the name now, in versions 4 and 5, and before; the icon is the one thing with a space in its name
$folders = @('Games\OpenTTD-Together', 'Games\OpenTTD Together', 'Games\OpenTTD-PX')     # the usual place on a drive now, in version 3.1, and before
$earlier = @{ '4215e9181c867581be133bc46e6da4b19addda89454a5b07a64061bc29d8deb0' = 'version 1'; '30aa7f5d7ba8c1f4eb32292a8fdd980648ade733ec7741c7dbf1d80c85e5efc8' = 'version 2'; '0106fc05b480cf3fe16469a2868e646ceb269e562c3d9de39fdfc94931b30215' = 'version 3'; '3dc3cdc457a2e147f03fc6e37f21a4ce1c743b00769053ae6c214b2578ab811b' = 'version 4'; 'd6bf5d782f78acd0298d5570bc02e3210dc71e0e81e2066732f7e857f0011afb' = 'version 4.1'; '11a3d1922943fac055a77aee2714e0a8502823b875ed7a2ac91b1fce35927bc2' = 'version 5' }
$note = 'moving-here.txt'     # lies in a folder while a game is being moved there; its second line says from where
$script:halves = @()
function Read-Note([string]$path) {
    # From where a game was being moved to this folder, or nothing.
    try { $lines = [IO.File]::ReadAllLines([IO.Path]::Combine($path, $note)) } catch { return '' }
    if ($lines.Count -lt 2) { return '' }
    $back = Full-Path $lines[1]
    if ($back -ne '' -and [IO.Directory]::Exists($back)) { return $back }
    return ''
}
function Find-Games {
    # Every game that an earlier package put on this computer: where the shortcut leads to, the usual place on each drive, and what a
    # search of the drives finds, because somebody may have moved it by hand. The search goes from the top downwards and stops after a while.
    if (-not $windows) { return @() }
    $places = New-Object Collections.Generic.List[string]
    foreach ($name in $shortcuts) {
        if ($desktop -eq '' -or -not (Test-Path -LiteralPath (Join-Path $desktop $name))) { continue }
        $target = Link-Target (Join-Path $desktop $name)
        if ($target -ne '') { $places.Add([IO.Path]::GetDirectoryName($target)) }
    }
    $todo = New-Object Collections.Generic.Queue[object]
    foreach ($d in @(Get-Drives)) { foreach ($name in $folders) { $places.Add($d.root + $name) }; $todo.Enqueue(@($d.root, 0)) }
    $skip = @('windows', 'windows.old', 'program files', 'program files (x86)', 'programdata', '$recycle.bin', 'system volume information', 'recovery', 'appdata', 'windowsapps', '$windows.~bt', '$windows.~ws', 'perflogs', 'node_modules', '.git')
    $clock = [Diagnostics.Stopwatch]::StartNew()
    while ($todo.Count -gt 0 -and $clock.ElapsedMilliseconds -lt 25000) {
        $at, $deep = $todo.Dequeue()
        try {
            foreach ($d in [IO.Directory]::GetDirectories($at)) {
                $name = [IO.Path]::GetFileName($d).ToLowerInvariant()
                if ($skip -contains $name -or $name.StartsWith('openttd-old-')) { continue }
                if (([IO.File]::GetAttributes($d) -band [IO.FileAttributes]::ReparsePoint) -ne 0) { continue }
                if ((Program-In $d) -ne '' -or [IO.File]::Exists($d + '\' + $note)) { $places.Add($d); continue }
                if ($deep -lt 6) { $todo.Enqueue(@($d, ($deep + 1))) }
            }
        } catch { $null = $_ }
    }
    $list = @()
    foreach ($place in $places) {
        $path = Full-Path "$place"
        if ($path -eq '') { continue }
        $back = Read-Note $path
        if ($back -ne '') { if (@($script:halves | Where-Object { $_.path -ieq $path }).Count -eq 0) { $script:halves += [pscustomobject]@{ path = $path; back = $back } }; continue }      # half a move, not a game of its own
        if (-not (Has-Game $path) -or @($list | Where-Object { $_.path -ieq $path }).Count -gt 0) { continue }
        $print = Fingerprint (Program-In $path)
        $name = $earlier[$print]
        if ($null -eq $name) { $name = 'another version' }
        if ($print -eq @($files | Where-Object { $_.path -eq $program })[0].sha256) { $name = 'the same program as in this package' }
        $saves = 0; try { $saves = @([IO.Directory]::GetFiles([IO.Path]::Combine($path, 'save'), '*.sav', [IO.SearchOption]::AllDirectories)).Count } catch { $saves = 0 }
        $list += [pscustomobject]@{ path = $path; text = ('{0}, saved games: {1}' -f $name, $saves) }
    }
    return @($list)
}
function Get-Drives {
    # The drives a game can go to, that of Windows last.
    $list = @()
    foreach ($d in [IO.DriveInfo]::GetDrives()) {
        try { if ($d.IsReady -and ($d.DriveType -eq 'Fixed' -or $d.DriveType -eq 'Removable')) { $list += [pscustomobject]@{ root = $d.RootDirectory.FullName; free = $d.AvailableFreeSpace; system = ($d.RootDirectory.FullName.Substring(0, 2) -ieq $env:SystemDrive) } } } catch { $null = $_ }
    }
    return @($list | Sort-Object system, root)
}
$script:asked = 0
function Ask([string]$question, [switch]$Last) {
    # The last question comes when everything is done already: a run without questions may leave out its answer, which is Enter then.
    $script:asked++
    if ($Answer.Count -ge $script:asked) { Write-Host (' ' + $question + ' ' + $Answer[$script:asked - 1]); return $Answer[$script:asked - 1] }
    if ($Answer.Count -gt 0) { if ($Last) { Write-Host (' ' + $question); return '' }; Stop-Here @('There is no answer left for this question.') }
    Write-Host (' ' + $question + ' ') -NoNewline -ForegroundColor White
    return [string](Read-Host)
}
function Open-Window([string]$start) {
    # The folder window of Windows. Nothing comes back if it was closed.
    try {
        Add-Type -AssemblyName System.Windows.Forms
        $window = New-Object System.Windows.Forms.FolderBrowserDialog
        $window.Description = 'Where shall the game go? If other things lie in the folder, the game gets a folder of its own in it.'
        $window.ShowNewFolderButton = $true
        if ($start -ne '') { $window.SelectedPath = $start }
        $front = New-Object System.Windows.Forms.Form
        $front.TopMost = $true
        $result = $window.ShowDialog($front)
        $front.Dispose()
        if ([string]$result -eq 'OK') { return $window.SelectedPath }
    } catch { Say 'The window does not open here. Type the folder instead.' 'Yellow' }
    return ''
}
function Settle([string]$text) {
    # Makes of an answer the folder of the game, or says why not and gives back nothing.
    $text = $text.Trim().Trim('"').Trim()
    if ($windows -and $text -match '^[A-Za-z]:?[\\/]?$') { $text = $text.Substring(0, 1).ToUpperInvariant() + ':\' + $folders[0] }
    $path = Full-Path $text
    if ($path -eq '') { Say 'That is no full path. It begins with the letter of a drive, for example D:\Games\Trains' 'Yellow'; return '' }
    if ($windows) {
        if (-not (Test-Path -LiteralPath $path.Substring(0, 3))) { Say ('There is no drive ' + $path.Substring(0, 2)) 'Yellow'; return '' }
        foreach ($place in @($env:SystemRoot, $env:ProgramFiles, ${env:ProgramFiles(x86)}, $env:ProgramData)) {
            if ("$place" -ne '' -and (Inside $path $place)) { Say ('Only an administrator may write into ' + $place + ', and the game keeps its saved games in its own folder. Choose another one.') 'Yellow'; return '' }
        }
        foreach ($place in @($env:OneDrive, $env:OneDriveConsumer, $env:OneDriveCommercial)) {
            if ("$place" -ne '' -and (Inside $path $place)) { Say 'That folder lies in OneDrive. Windows would send the whole game, 2.6 GB, to the internet. Choose another one.' 'Yellow'; return '' }
        }
    }
    if ((Inside $path $here) -or (Inside $here $path)) { Say 'This installer itself lies there. Choose another folder.' 'Yellow'; return '' }
    if ([IO.File]::Exists($path)) { Say 'That is a file, not a folder.' 'Yellow'; return '' }
    if ((Test-Path -LiteralPath $path -PathType Container) -and -not (Is-Ours $path)) {
        $other = @(Get-ChildItem -LiteralPath $path -Force -ErrorAction SilentlyContinue | Select-Object -First 1)
        if ($other.Count -gt 0) { $path = Join-Path $path 'OpenTTD-Together' }                 # a folder of its own, beside the other things
    }
    try {
        $made = -not (Test-Path -LiteralPath $path)
        $null = New-Item -ItemType Directory -Force -Path $path
        $probe = Join-Path $path 'write-test.tmp'
        [IO.File]::WriteAllText($probe, 'x'); [IO.File]::Delete($probe)
        if ($made) { [IO.Directory]::Delete($path) }
    } catch { Say ('The game cannot be written there: ' + $_.Exception.Message) 'Yellow'; return '' }
    return $path
}
function Is-Ours([string]$path) {
    # Our game, also one whose installation was stopped in the middle.
    if (Has-Game $path) { return $true }
    return ((Test-Path -LiteralPath (Join-Path $path '_download')) -or (Test-Path -LiteralPath (Join-Path $path 'content_download')) -or (Test-Path -LiteralPath (Join-Path $path $note)))
}
function Choose-Game($games) {
    # Which of several games is meant.
    while ($true) {
        Write-Host ''
        Say ('There are {0} earlier installations on this computer:' -f $games.Count) 'White'
        for ($n = 0; $n -lt $games.Count; $n++) { Say ('   {0}   {1}' -f ($n + 1), $games[$n].path); Say ('       ' + $games[$n].text) }
        Write-Host ''
        $number = 0
        if ([int]::TryParse((Ask 'Which one is to be updated? The others stay as they are. Its number:').Trim(), [ref]$number) -and $number -ge 1 -and $number -le $games.Count) { return $games[$number - 1] }
    }
}
function Choose-Folder($game) {
    $there = ''; if ($null -ne $game) { $there = $game.path }
    $need = 0; foreach ($file in $files) { $need += [long]$file.bytes }
    while ($true) {
        $choices = @()
        Write-Host ''
        if ($there -ne '') {
            Say 'This is an UPDATE. Only what is new is added. Saved games and settings stay.' 'White'
            Say ('The game is here:  ' + $there)
            Say ('                   ' + $game.text)
            # A folder that still has the name of an earlier version may get the new one.
            $named = Join-Path (Split-Path -Parent $there) 'OpenTTD-Together'
            $leaf = Split-Path -Leaf $there
            if (('OpenTTD-PX', 'OpenTTD Together') -contains $leaf -and -not (Test-Path -LiteralPath $named)) {
                $choices += [pscustomobject]@{ path = $named; text = 'Update it, and call its folder OpenTTD-Together' }
                $choices += [pscustomobject]@{ path = $there; text = ('Update it, and its folder stays ' + $leaf) }
            } else { $named = ''; $choices += [pscustomobject]@{ path = $there; text = 'Update it where it is' } }
        } else { Say 'This is a NEW INSTALLATION. No earlier package was found on this computer.' 'White'; Say ('Where shall the game go? It needs {0}.' -f (Size $need)) 'White' }
        foreach ($d in @(Get-Drives)) {
            $path = $d.root + $folders[0]
            if ($path -ieq $there -or ($there -ne '' -and $path -ieq $named)) { continue }
            $room = (Size $d.free) + ' free'; if ($d.system) { $room += ', Windows drive' }
            $first = ''; if ($there -ne '') { $first = 'Move it to  ' }
            $choices += [pscustomobject]@{ path = $path; text = ('{0}{1,-28} {2}' -f $first, $path, $room) }
        }
        $last = 'Another folder, chosen in a window'; if ($there -ne '') { $last = 'Move it to another folder, chosen in a window' }
        $choices += [pscustomobject]@{ path = '?'; text = $last }
        for ($n = 0; $n -lt $choices.Count; $n++) { Say ('   {0}   {1}' -f ($n + 1), $choices[$n].text) }
        Write-Host ''
        Say 'Type a number and press Enter. Or type a folder, such as D:\My Games\Trains'
        $text = (Ask '>').Trim()
        if ($text -eq '') { continue }
        $number = 0
        if ([int]::TryParse($text, [ref]$number)) {
            if ($number -lt 1 -or $number -gt $choices.Count) { Say ('There is no number ' + $text) 'Yellow'; continue }
            $text = $choices[$number - 1].path
            if ($text -eq '?') { $text = Open-Window $there; if ($text -eq '') { continue } }
        }
        if ($there -ne '' -and (Full-Path $text) -ieq $there) { return $there }
        $path = Settle $text
        if ($path -eq '') { continue }
        if ($there -ne '' -and $path -ieq $named) { return $path }
        if ($there -ne '' -and ((Inside $path $there) -or (Inside $there $path))) { Say 'The new folder and the old one must not lie in each other. Choose another one.' 'Yellow'; continue }
        Write-Host ''
        if ($there -ne '') { Say ('The game moves from  ' + $there) 'White'; Say ('                 to  ' + $path) 'White' } else { Say ('The game goes into  ' + $path) 'White' }
        if ((Ask 'Right? Enter for yes, N to choose again:').Trim() -notmatch '^[nN]') { return $path }
    }
}
Write-Host ''
Say '2 of 5  Where the game goes' 'White'
$from = ''
if ($Folder -eq '') {
    if (-not $windows) { Stop-Here @('Give the folder with -Folder.') }
    Say '        Looking for an earlier installation on all drives ...'
    $games = @(Find-Games)
    foreach ($half in @($script:halves)) {
        if ($CheckOnly) { break }
        Write-Host ''
        Say 'A move of the game was stopped in the middle. Nothing is lost.' 'White'
        Say ('   from  ' + $half.back)
        Say ('     to  ' + $half.path)
        if ((Ask 'Enter to go on with it, N for something else:').Trim() -notmatch '^[nN]$') { $from = $half.back; $Folder = $half.path; break }
        Say 'Then the half copy may be deleted by hand.' 'Yellow'
    }
    $game = $null
    if ($Folder -ne '') { $games = @() }
    if ($games.Count -eq 1) { $game = $games[0] } elseif ($games.Count -gt 1) { $game = Choose-Game $games }
    if ($null -ne $game) { $from = $game.path }
    if ($CheckOnly) { if ($from -eq '') { Stop-Here @('There is no game yet.') }; $Folder = $from } elseif ($Folder -eq '') { $Folder = Choose-Folder $game }
    if ($from -ieq $Folder) { $from = '' }
}
$Folder = Full-Path $Folder
# What has another value since a certain version. An older settings file may follow, if the player wants that: asked once for each version, and only about values
# that are still as the game or an earlier package set them. A line that is missing has the game's own value.
$answered = 'together.txt'
$changes = @(
    [pscustomobject]@{ since = '4'; section = 'music'; name = 'playing'; old = 'true'; missing = $true; new = 'false'; says = 'The music is off at the start. The button with the loudspeaker turns it on.' },
    [pscustomobject]@{ since = '4'; section = 'difficulty'; name = 'rain'; old = 'true'; missing = $false; new = 'false'; says = 'The rain is off. It also made the whole map dark, like night.' },
    [pscustomobject]@{ since = '4'; section = 'economy'; name = 'town_layout'; old = '0'; missing = $true; new = '4'; says = 'In new worlds each town has its own road layout: only so do shops, schools and the police find a place.' },
    [pscustomobject]@{ since = '5.3'; section = 'vehicle'; name = 'drive_through_train_depot'; old = 'false'; missing = $true; new = 'true'; says = 'In new worlds trains drive through two depots that stand back to back.' }
)
function Version-Of([string]$text) {
    # The version in the first line of a file, or 0.
    if ($text -match '^OpenTTD Together (\d+(\.\d+)?)') { $n = $Matches[1]; if ($n -notmatch '\.') { $n += '.0' }; return [version]$n }
    return [version]'0.0'
}
function Find-Setting([string[]]$lines, [string]$section, [string]$name) {
    # Where a setting stands: the line of its section and its own, -1 where there is none, and its value.
    $at = -1
    for ($i = 0; $i -lt $lines.Length; $i++) {
        $line = $lines[$i].Trim()
        if ($line.StartsWith('[')) { if ($at -ge 0) { break }; if ($line -eq ('[' + $section + ']')) { $at = $i }; continue }
        if ($at -lt 0) { continue }
        $cut = $line.IndexOf('=')
        if ($cut -gt 0 -and $line.Substring(0, $cut).Trim() -eq $name) { return [pscustomobject]@{ section = $at; line = $i; value = $line.Substring($cut + 1).Trim() } }
    }
    return [pscustomobject]@{ section = $at; line = -1; value = '' }
}
function Old-Settings([string]$settings, [version]$known) {
    $lines = [IO.File]::ReadAllLines($settings, (New-Object Text.UTF8Encoding ($false)))
    foreach ($c in $changes) {
        if ((Version-Of ('OpenTTD Together ' + $c.since)) -le $known) { continue }
        $found = Find-Setting $lines $c.section $c.name
        if (($found.line -ge 0 -and $found.value -eq $c.old) -or ($found.line -lt 0 -and $c.missing)) { $c }
    }
}
function Change-Settings([string]$settings, $wanted) {
    $utf8 = New-Object Text.UTF8Encoding ($false)
    $lines = New-Object Collections.Generic.List[string]
    foreach ($line in [IO.File]::ReadAllLines($settings, $utf8)) { $lines.Add($line) }
    foreach ($c in $wanted) {
        $found = Find-Setting $lines.ToArray() $c.section $c.name
        $text = $c.name + ' = ' + $c.new
        if ($found.line -ge 0) { $lines[$found.line] = $text }
        elseif ($found.section -ge 0) { $lines.Insert($found.section + 1, $text) }
        else { $lines.Add(''); $lines.Add('[' + $c.section + ']'); $lines.Add($text) }
    }
    [IO.File]::WriteAllLines($settings, $lines.ToArray(), $utf8)
}
$take = @()
$now = Join-Path $(if ($from -ne '') { $from } else { $Folder }) 'openttd.cfg'
if (-not $CheckOnly -and (Test-Path -LiteralPath $now)) {
    $remembered = Join-Path (Split-Path -Parent $now) $answered
    $take = @(Old-Settings $now $(if (Test-Path -LiteralPath $remembered) { Version-Of ([IO.File]::ReadAllText($remembered)) } else { [version]'0.0' }))
    if ($take.Count -gt 0) {
        Write-Host ''
        Say 'Some settings have a new value in this version. Your settings file still has the old one:' 'White'
        foreach ($c in $take) { Say ('  - ' + $c.says) }
        if ((Ask 'Enter to take the new value, N to leave your settings as they are:').Trim() -match '^[nN]') { $take = @(); Say 'Your settings stay as they are.' }
    }
}
if ($Folder -eq '' -or ($windows -and $Folder.Length -le 3)) { Stop-Here @('The folder must be a full path, for example D:\Games\Trains') }
Say ('        ' + $Folder)

if ($windows -and -not $CheckOnly) {
    # A running game holds its files, and writes its settings over ours when it ends.
    foreach ($p in @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like 'openttd*' })) {
        $at = ''
        try { $at = "$($p.Path)" } catch { $at = '' }
        if ($at -eq '' -or (Inside $at $Folder) -or (Inside $at $from)) { Stop-Here @('The game is running. Save, close it, and start INSTALL.cmd again. Nothing was changed.') }
    }
}

# ---- The move. Every file is copied, read again and compared before the old one goes. A stop at any moment loses nothing: the next run goes on.
$moved = New-Object Collections.Generic.List[object]
$kept = @()
if ($from -ne '') {
    $all = @(Get-ChildItem -LiteralPath $from -Recurse -Force -File | Where-Object { -not (Inside $_.FullName (Join-Path $from '_download')) -and $_.Name -ne $note })
    $sum = 0; foreach ($f in $all) { $sum += $f.Length }
    if ((Test-Path -LiteralPath $Folder -PathType Container) -and @(Get-ChildItem -LiteralPath $Folder -Force).Count -eq 0) { [IO.Directory]::Delete($Folder) }
    if ([IO.Path]::GetPathRoot($from) -ieq [IO.Path]::GetPathRoot($Folder) -and -not (Test-Path -LiteralPath $Folder)) {
        $null = New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Folder)
        [IO.Directory]::Move($from, $Folder)                                                       # on the same drive: one step
        Say '        Moved.'
    } else {
        $free = (New-Object IO.DriveInfo ([IO.Path]::GetPathRoot($Folder))).AvailableFreeSpace
        if ($free -lt $sum + 600MB -and -not (Test-Path -LiteralPath $Folder)) { Stop-Here @(('Not enough room: {0} free, {1} needed. Nothing was changed.' -f (Size $free), (Size ($sum + 600MB)))) }
        $null = New-Item -ItemType Directory -Force -Path $Folder
        $again = (Read-Note $Folder) -ieq $from                                                     # the rest of an earlier move: what lies there is our own copy
        [IO.File]::WriteAllText((Join-Path $Folder $note), "A game is being moved here. If that was stopped, start INSTALL.cmd again. It comes from:`r`n$from`r`n")
        Say ('        Moving {0} files, {1}' -f $all.Count, (Size $sum))
        $done = 0; $shown = -1
        foreach ($f in $all) {
            $to = Join-Path $Folder $f.FullName.Substring($from.Length).TrimStart('\', '/')
            $print = Fingerprint $f.FullName
            $there = Test-Path -LiteralPath $to -PathType Leaf
            if (-not $there -or (Fingerprint $to) -ne $print) {
                $ours = $false
                if ($there) { $rel = $f.FullName.Substring($from.Length).TrimStart('\', '/').Replace('\', '/'); $ours = @($files | Where-Object { $_.path -eq $rel }).Count -gt 0 }
                if ($there -and -not $ours -and -not $again) { $kept += $f.FullName; continue }                      # another file of that name is there, perhaps a saved game: both stay
                $null = New-Item -ItemType Directory -Force -Path (Split-Path -Parent $to)
                [IO.File]::Copy($f.FullName, $to + '.new', $true)
                if ((Fingerprint ($to + '.new')) -ne $print) { Stop-Here @(('This file could not be copied: ' + $f.FullName), 'The game is still complete in its old place. Start INSTALL.cmd again.') }
                if ($there) { Remove-Item -LiteralPath $to -Force }
                Move-Item -LiteralPath ($to + '.new') -Destination $to
                [IO.File]::SetLastWriteTimeUtc($to, $f.LastWriteTimeUtc)
            }
            $moved.Add($f.FullName)
            $done += $f.Length; $percent = [int][Math]::Floor(100.0 * $done / [Math]::Max([double]1, [double]$sum))
            if ($percent -ge $shown + 5) { $shown = $percent; Write-Host ("`r         {0} % " -f $percent) -NoNewline }
        }
        Write-Host ''
    }
}

# ---- 3. What is there already
Write-Host ''
Say '3 of 5  Looking at what is there already' 'White'
$wrong = @{}
$right = 0
foreach ($file in $files) {
    if (Is-Right $file) { $right++ }
    else { if (-not $wrong.ContainsKey($file.source)) { $wrong[$file.source] = @() }; $wrong[$file.source] += $file }
}
Say ('        {0} of {1} files are there and right' -f $right, $files.Count)
if ($right -gt 0 -and $right -lt $files.Count) { Say ('        Only the other {0} are added.' -f ($files.Count - $right)) }

if ($CheckOnly) {
    foreach ($id in $wrong.Keys) { foreach ($file in $wrong[$id]) { Say ('        missing or different: ' + $file.path) 'Yellow' } }
    if ($wrong.Count -gt 0) { exit 1 }
}

# ---- 4. Fetch and unpack
$todo = @($sources | Where-Object { $wrong.ContainsKey($_.id) })
Write-Host ''
if ($todo.Count -eq 0) { Say '4 of 5  Nothing to fetch' 'White' }
else {
    $sum = 0; $final = 0
    foreach ($s in $todo) { if ($s.url -ne '') { $sum += [long]$s.bytes }; foreach ($file in $wrong[$s.id]) { $final += [long]$file.bytes } }
    if ($sum -eq 0) { Say '4 of 5  Nothing to fetch from the internet: what is new lies in this package' 'White' }
    else { Say ('4 of 5  Fetching {0} packages, {1}' -f $todo.Count, (Size $sum)) 'White' }
    $null = New-Item -ItemType Directory -Force -Path $Folder
    $drive = [IO.Path]::GetFullPath($Folder)
    if ($windows) { $drive = [IO.Path]::GetPathRoot($drive) }
    $free = (New-Object IO.DriveInfo ($drive)).AvailableFreeSpace
    $need = $final + 600MB
    if ($free -lt $need) { Stop-Here @(('Not enough room: {0} free, {1} needed.' -f (Size $free), (Size $need))) }
}
$store = Join-Path $Folder '_download'
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

function Get-Download($source) {
    # Gives back a file that has exactly the size and the fingerprint of sources.csv, or stops.
    if ($source.url -eq '') { return (Join-Path $here ($source.file.Replace('/', $slash))) }
    $null = New-Item -ItemType Directory -Force -Path $store
    $part = Join-Path $store $source.file
    $why = ''
    foreach ($attempt in 1..6) {
        $have = 0
        if (Test-Path -LiteralPath $part) { $have = (Get-Item -LiteralPath $part).Length }
        if ($have -gt [long]$source.bytes) { Remove-Item -LiteralPath $part -Force; $have = 0 }
        if ($have -lt [long]$source.bytes) {
            $curl = Get-Command curl.exe, curl -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
            if ($null -ne $curl -and $attempt -le 4) {
                & $curl.Source --location --fail --progress-bar --connect-timeout 20 --ssl-revoke-best-effort --speed-limit 1000 --speed-time 40 --continue-at - --output $part $source.url
                if ($LASTEXITCODE -ne 0) { $why = 'curl says error ' + $LASTEXITCODE }
            } else {
                try { (New-Object Net.WebClient).DownloadFile($source.url, $part) } catch { $why = $_.Exception.Message }
            }
            $have = 0
            if (Test-Path -LiteralPath $part) { $have = (Get-Item -LiteralPath $part).Length }
        }
        if ($have -eq [long]$source.bytes) {
            if ((Fingerprint $part) -eq $source.sha256) { return $part }
            $why = 'the file has another content than the tested one'
            Remove-Item -LiteralPath $part -Force
        } elseif ($why -eq '') { $why = 'only {0} of {1} bytes came' -f $have, $source.bytes }
        if ($attempt -lt 6) { Say ('        ' + $why + ' - trying again') 'Yellow'; Start-Sleep -Seconds 3 }
    }
    Stop-Here @(('Could not fetch: {0} {1}' -f $source.name, $source.version), ('from ' + $source.url), ('Reason: ' + $why),
        'Look whether this computer is on the internet, and start INSTALL.cmd again. It goes on from here.')
}

$waiting = New-Object Collections.Generic.List[string]
function Save-Stream($stream, [string]$path) {
    # Written beside its place first, so that a stop in the middle never leaves half a file under the right name.
    # A file that takes the place of another one waits there until all of them are ready: see Exchange.
    $null = New-Item -ItemType Directory -Force -Path (Split-Path -Parent $path)
    $new = $path + '.new'
    $out = [IO.File]::Create($new)
    try { $stream.CopyTo($out) } finally { $out.Dispose() }
    if (Test-Path -LiteralPath $path) { if (-not $waiting.Contains($path)) { $waiting.Add($path) } } else { Move-Item -LiteralPath $new -Destination $path }
}
function Exchange {
    # The new files take the places of the old ones, all in one go and the program last. Until then the game before is complete, so it starts after a stop at
    # any moment. The languages of the new program have been laid into a folder of their own already.
    foreach ($path in $waiting) {
        $done = $false
        foreach ($attempt in 1..4) {                                                              # a virus scanner may still be reading the new file
            try { [IO.File]::Replace($path + '.new', $path, [NullString]::Value); $done = $true; break }                   # one step for the disk
            catch { if ($attempt -lt 4) { Start-Sleep -Milliseconds 400 } }
        }
        if ($done) { continue }
        # A stick, for example, does not know that step. The old file goes aside first, and comes back if the new one cannot take its place.
        $aside = $path + '.old'
        try {
            if (Test-Path -LiteralPath $aside) { Remove-Item -LiteralPath $aside -Force }
            Move-Item -LiteralPath $path -Destination $aside -Force
            try { Move-Item -LiteralPath ($path + '.new') -Destination $path } catch { Move-Item -LiteralPath $aside -Destination $path; throw }
            Remove-Item -LiteralPath $aside -Force
        } catch { Stop-Here @(('This file could not be exchanged: ' + $path), $_.Exception.Message, 'Close the game and every window of its folder, and start INSTALL.cmd again.') }
    }
    $waiting.Clear()
}

function Expand-Zip([string]$package, $wanted) {
    $list = @{}
    foreach ($file in $wanted) { $list[$file.inside] = $file }
    $zip = [IO.Compression.ZipFile]::OpenRead($package)
    try {
        foreach ($entry in $zip.Entries) {
            $name = $entry.FullName.Replace('\', '/')
            if (-not $list.ContainsKey($name)) { continue }
            $in = $entry.Open()
            try { Save-Stream $in (Target $list[$name].path) } finally { $in.Dispose() }
        }
    } finally { $zip.Dispose() }
}

function Expand-Gz([string]$package, [string]$path) {
    $raw = [IO.File]::OpenRead($package)
    try {
        $gz = New-Object IO.Compression.GZipStream ($raw, [IO.Compression.CompressionMode]::Decompress)
        try { Save-Stream $gz $path } finally { $gz.Dispose() }
    } finally { $raw.Dispose() }
}

function Expand-Tar([string]$package, $wanted) {
    # A tar is a row of 512-byte headers, each followed by its file, filled up to 512 bytes.
    $list = @{}
    foreach ($file in $wanted) { $list[$file.inside] = $file }
    $bytes = [IO.File]::ReadAllBytes($package)
    $at = 0
    while ($at + 512 -le $bytes.Length -and $bytes[$at] -ne 0) {
        $name = [Text.Encoding]::ASCII.GetString($bytes, $at, 100).Trim([char[]]@([char]0))
        $size = [Convert]::ToInt64([Text.Encoding]::ASCII.GetString($bytes, $at + 124, 12).Trim([char[]]@([char]0, [char]32)), 8)
        if ($list.ContainsKey($name)) {
            $in = New-Object IO.MemoryStream ($bytes, [int]($at + 512), [int]$size)
            try { Save-Stream $in (Target $list[$name].path) } finally { $in.Dispose() }
        }
        $at += 512 + [long]([Math]::Ceiling($size / 512) * 512)
    }
}

function Add-Static([string]$settings, [string]$ours) {
    # Settings from an older package get the sets that are always on (section newgrf-static). All other lines stay as they are.
    $utf8 = New-Object Text.UTF8Encoding ($false)
    $want = @()
    $in = $false
    foreach ($line in [IO.File]::ReadAllLines($ours, $utf8)) {
        if ($line -match '^\s*\[') { $in = $line.Trim() -eq '[newgrf-static]'; continue }
        if ($in -and $line.Trim() -ne '') { $want += $line }
    }
    $names = @($want | ForEach-Object { ($_ -split '=')[0].Trim().Split('|')[-1] })
    $new = New-Object Collections.Generic.List[string]
    $in = $false
    $done = $false
    $old = [IO.File]::ReadAllLines($settings, $utf8)
    foreach ($line in $old) {
        if ($line -match '^\s*\[') {
            $in = $line.Trim() -eq '[newgrf-static]'
            $new.Add($line)
            if ($in -and -not $done) { foreach ($w in $want) { $new.Add($w) }; $done = $true }
            continue
        }
        if ($in -and $names -contains ($line -split '=')[0].Trim().Split('|')[-1].Split('/\')[-1]) { continue }      # an older line for the same set
        $new.Add($line)
    }
    if (-not $done) { $new.Add(''); $new.Add('[newgrf-static]'); foreach ($w in $want) { $new.Add($w) } }
    if (($new.ToArray() -join "`n") -cne ($old -join "`n")) {
        # Written beside its place and then exchanged in one step: a stop at any moment leaves the old file or the new one.
        [IO.File]::WriteAllText($settings + '.new', (($new.ToArray() -join "`r`n") + "`r`n"), $utf8)
        [IO.File]::Replace($settings + '.new', $settings, $settings + '.before')
    }
}

$number = 0
foreach ($source in $todo) {
    $number++
    Say ('        [{0}/{1}] {2} {3}, {4}' -f $number, $todo.Count, $source.name, $source.version, (Size ([long]$source.bytes))) 'Cyan'
    $package = Get-Download $source
    $wanted = $wrong[$source.id]
    switch ($source.how) {
        'zip' { Expand-Zip $package $wanted }
        'gz' { Expand-Gz $package (Target $wanted[0].path) }
        'gztar' {
            $tar = $package + '.tar'
            if (Test-Path -LiteralPath $tar) { Remove-Item -LiteralPath $tar -Force }
            Expand-Gz $package $tar
            Expand-Tar $tar $wanted
            Remove-Item -LiteralPath $tar -Force
        }
        'file' {
            $in = [IO.File]::OpenRead($package)
            try { Save-Stream $in (Target $wanted[0].path) } finally { $in.Dispose() }
        }
        default { Stop-Here @('sources.csv holds something this script does not know: ' + $source.how) }
    }
    foreach ($file in $wanted) {
        $at = Target $file.path
        if ($waiting.Contains($at)) { $at += '.new' }
        if (-not (Is-Right $file $at)) { Stop-Here @(('This file did not come out right: ' + $file.path), 'Start INSTALL.cmd again. If it says the same, show a picture of this window to whoever gave you the package.') }
    }
    if ($source.url -ne '') { Remove-Item -LiteralPath $package -Force }
}
Exchange
if (Test-Path -LiteralPath $store) { if (@(Get-ChildItem -LiteralPath $store).Count -eq 0) { Remove-Item -LiteralPath $store -Force } }

# The settings are laid down once. The game writes its own into the same file later, and those stay.
if (-not $CheckOnly) {
    $settings = Target 'openttd.cfg'
    if (-not (Test-Path -LiteralPath $settings)) { Copy-Item -LiteralPath (Join-Path $here 'openttd.cfg') -Destination $settings }
    else { Add-Static $settings (Join-Path $here 'openttd.cfg'); if ($take.Count -gt 0) { Change-Settings $settings $take } }
    [IO.File]::WriteAllText((Target $answered), "OpenTTD Together @VERSION@`r`nThe questions about settings with a new value have been answered up to this version. Without this file INSTALL.cmd asks all of them again.`r`n")
    if ($windows) {
        # A file from the internet carries a mark that makes Windows ask before it starts.
        foreach ($name in $program, 'openttd.cfg', 'START.cmd', 'SEND-LOG.cmd', 'send-log.ps1') { if (Test-Path -LiteralPath (Target $name)) { Unblock-File -LiteralPath (Target $name) } }
    }
}
function Set-Icon([bool]$wanted) {
    # The icon on the desktop, or none. START.cmd in the folder of the game starts it in the same way.
    $first = 0
    if ($wanted) {
        $shell = New-Object -ComObject WScript.Shell
        $link = $shell.CreateShortcut((Join-Path $desktop $shortcuts[0]))
        $link.TargetPath = Target $program
        # -X: look for sets only in this folder, not in what an older game left in Documents. -c: the settings of this folder,
        # also when somebody deleted them to begin anew; without it the game would go to Documents then.
        $link.Arguments = '-X -c "' + (Target 'openttd.cfg') + '"'
        $link.WorkingDirectory = $Folder
        $link.IconLocation = (Target $program) + ',0'
        $link.Save()
        $first = 1
    }
    foreach ($name in $shortcuts[$first..2]) {
        $old = Join-Path $desktop $name
        if (-not (Test-Path -LiteralPath $old)) { continue }
        $leads = Link-Target $old
        if (($program, $before) -notcontains [IO.Path]::GetFileName($leads)) { continue }
        # With a new icon the one of an earlier version goes, for it leads to the same game, or to where it was. Without one, only what leads to this game.
        if ($wanted -or [IO.Path]::GetDirectoryName($leads) -ieq $Folder -or ($from -ne '' -and [IO.Path]::GetDirectoryName($leads) -ieq $from)) { Remove-Item -LiteralPath $old -Force }
    }
}

# ---- 5. The whole installation once more
Write-Host ''
Say '5 of 5  Checking every file' 'White'
$bad = @()
$text = New-Object Text.StringBuilder
foreach ($file in $files) {
    $path = Target $file.path
    $print = 'missing'
    if (Test-Path -LiteralPath $path -PathType Leaf) { $print = Fingerprint $path }
    if ($print -ne $file.sha256) { $bad += $file.path }
    $null = $text.Append($file.path + '|' + $print + "`n")
}
$sha = [Security.Cryptography.SHA256]::Create()
$code = ([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::ASCII.GetBytes($text.ToString())))).Replace('-', '')
Write-Host ''
if ($bad.Count -gt 0) {
    Say ('{0} FILES ARE NOT RIGHT:' -f $bad.Count) 'Red'
    foreach ($path in $bad) { Say ('  ' + $path) 'Red' }
    Say 'Start INSTALL.cmd again.' 'Yellow'
    exit 1
}
Say ('ALL {0} FILES ARE RIGHT.' -f $files.Count) 'Green'
# Nothing that was fetched is needed any more. Something is only left where an earlier run was stopped just after its last file.
if (-not $CheckOnly -and (Test-Path -LiteralPath $store)) { Remove-Item -LiteralPath $store -Recurse -Force -ErrorAction SilentlyContinue }
if ($moved.Count -gt 0) {
    # Now that the new place is complete, the old one goes: only the files that were copied and compared, then the empty folders.
    foreach ($path in $moved) { try { [IO.File]::SetAttributes($path, [IO.FileAttributes]::Normal); [IO.File]::Delete($path) } catch { $kept += $path } }
    if (Test-Path -LiteralPath (Join-Path $from $note)) { Remove-Item -LiteralPath (Join-Path $from $note) -Force -ErrorAction SilentlyContinue }      # of a move before this one
    if (Test-Path -LiteralPath (Join-Path $from '_download')) { Remove-Item -LiteralPath (Join-Path $from '_download') -Recurse -Force -ErrorAction SilentlyContinue }
    foreach ($d in @(Get-ChildItem -LiteralPath $from -Recurse -Force -Directory | Sort-Object { $_.FullName.Length } -Descending)) { try { [IO.Directory]::Delete($d.FullName) } catch { $null = $_ } }
    try { [IO.Directory]::Delete($from) } catch { $null = $_ }
    if ($kept.Count -gt 0) { Say ('These stay in the old place, because another file of the same name lies in the new one: ' + $kept.Count) 'Yellow'; foreach ($path in @($kept | Select-Object -First 10)) { Say ('  ' + $path) 'Yellow' } }
}
if (Test-Path -LiteralPath (Join-Path $Folder $note)) { Remove-Item -LiteralPath (Join-Path $Folder $note) -Force }
if (-not $CheckOnly -and (Test-Path -LiteralPath (Join-Path $Folder $before))) {
    # The program of an earlier version, under its old name. It goes only now, when the new one is there and right.
    try { [IO.File]::Delete((Join-Path $Folder $before)); Say ('The program is called ' + $program + ' now. The old one, ' + $before + ', is gone.') } catch { Say ('Delete this file by hand, it is the old program: ' + (Join-Path $Folder $before)) 'Yellow' }
}
if (-not $CheckOnly) {
    # The languages of the version before: only its program could read them.
    $mine = @($files | Where-Object { $_.path -like 'lang/*/*.lng' } | Select-Object -First 1)
    if ($mine.Count -eq 1) {
        $stays = $mine[0].path.Split('/')[1]
        foreach ($d in @(Get-ChildItem -LiteralPath (Target 'lang') -Force -Directory | Where-Object { $_.Name -ne $stays }) + @(Get-Item -LiteralPath (Target 'lang'))) {
            foreach ($f in @(Get-ChildItem -LiteralPath $d.FullName -Force -File | Where-Object { $_.Extension -eq '.lng' })) { try { [IO.File]::Delete($f.FullName) } catch { $null = $_ } }
            if (@(Get-ChildItem -LiteralPath $d.FullName -Force).Count -eq 0) { try { [IO.Directory]::Delete($d.FullName) } catch { $null = $_ } }
        }
    }
}
if ($windows -and -not $CheckOnly -and -not $NoShortcut) {
    Write-Host ''
    $wanted = (Ask 'An icon "OpenTTD Together" on the desktop? Enter for yes, N for no:' -Last).Trim() -notmatch '^[nN]'
    Set-Icon $wanted
    if (-not $wanted) { Say 'No icon. START.cmd in the folder of the game starts it.' }
    Write-Host ''
}
Say ('The game is in  ' + $Folder) 'Green'
Say ('Code of this installation:  {0}-{1}' -f $code.Substring(0, 4), $code.Substring(4, 4)) 'Green'
Say 'Every computer that plays along must show the same code.'
foreach ($line in $warnings) { Say $line 'Yellow' }
exit 0
