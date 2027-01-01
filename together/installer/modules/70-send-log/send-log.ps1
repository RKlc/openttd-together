# Packs what is needed to find a fault of the game into one zip on the desktop. Started by SEND-LOG.cmd, in the folder of the game.
#   send-log.ps1 [-To <folder for the zip>] [-Quiet]        -Quiet: no window with the finished file and no key to press at the end
# It only reads. What it never takes along: private.cfg and secrets.cfg, which hold addresses, passwords and keys, and a crash*.dmp, which is a copy of the memory. The names of players and companies can be in a crash report and in a
# saved game. The name of the Windows account is taken out of every text.
# Works in Windows PowerShell 5.1, which every Windows 10 and 11 has, and in PowerShell 7.
param([string]$To = '', [switch]$Quiet)
$ErrorActionPreference = 'Stop'
try {
    $game = $PSScriptRoot
    if ($To -eq '') { $To = [Environment]::GetFolderPath('Desktop'); if ($To -eq '' -or -not (Test-Path -LiteralPath $To)) { $To = $game } }
    $stamp = Get-Date -Format 'yyyy-MM-dd-HHmm'
    $zip = Join-Path $To ('OpenTTD-Together-log-' + $stamp + '.zip')
    $box = Join-Path ([IO.Path]::GetTempPath()) ('openttd-together-log-' + [Guid]::NewGuid().ToString('N'))
    [void](New-Item -ItemType Directory -Path $box)
    Write-Host ''; Write-Host ' OpenTTD Together: packing what is needed to find a fault' -ForegroundColor White; Write-Host ''

    # the newest files of each kind, with the folder below the game where they lie
    $kinds = @(
        @{ folder = ''; filter = 'crash*.log'; count = 5 }, @{ folder = ''; filter = 'crash*.sav'; count = 2 }, @{ folder = ''; filter = 'crash*.png'; count = 2 },
        @{ folder = 'screenshot'; filter = 'crash*.png'; count = 2 }, @{ folder = ''; filter = 'desync*'; count = 6 }, @{ folder = ''; filter = 'inconsistency*'; count = 4 }, @{ folder = ''; filter = 'session*.log'; count = 6 },
        @{ folder = 'save\autosave'; filter = '*.sav'; count = 3 }, @{ folder = ''; filter = 'openttd.cfg'; count = 1 }, @{ folder = ''; filter = 'together.txt'; count = 1 }
    )
    $taken = 0
    foreach ($kind in $kinds) {
        $from = $game; if ($kind.folder -ne '') { $from = Join-Path $game $kind.folder }
        if (-not (Test-Path -LiteralPath $from)) { continue }
        $files = @(Get-ChildItem -LiteralPath $from -Filter $kind.filter -File | Sort-Object LastWriteTime -Descending | Select-Object -First $kind.count)
        foreach ($file in $files) {
            try {
                # opened for sharing, because the game may still be running and writing its log
                $in = New-Object IO.FileStream ($file.FullName, [IO.FileMode]::Open, [IO.FileAccess]::Read, ([IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete))
                $out = [IO.File]::Create((Join-Path $box $file.Name)); $in.CopyTo($out); $out.Close(); $in.Close(); $taken++
                Write-Host ('   {0,-46} {1,9:N0} KB   {2:yyyy-MM-dd HH:mm}' -f $file.Name, ($file.Length / 1KB), $file.LastWriteTime)
            } catch { Write-Host ('   ' + $file.Name + ' could not be read: ' + $_.Exception.Message) }
        }
    }

    # the recordings of the game, if the player has switched them on: the newest one, and the one before it, for after a crash the game has often been started once more
    foreach ($name in 'recording', 'recording-second', 'recording-1') {
        foreach ($file in @('start.sav', 'steps.log')) {
            $path = Join-Path (Join-Path $game $name) $file; if (-not (Test-Path -LiteralPath $path)) { continue }
            try {
                [void](New-Item -ItemType Directory -Force -Path (Join-Path $box $name))
                $in = New-Object IO.FileStream ($path, [IO.FileMode]::Open, [IO.FileAccess]::Read, ([IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete))
                $out = [IO.File]::Create((Join-Path (Join-Path $box $name) $file)); $in.CopyTo($out); $out.Close(); $in.Close(); $taken++
                $about_ = Get-Item -LiteralPath $path; Write-Host ('   {0,-46} {1,9:N0} KB   {2:yyyy-MM-dd HH:mm}' -f ($name + '\' + $file), ($about_.Length / 1KB), $about_.LastWriteTime)
            } catch { Write-Host ('   ' + $name + '\' + $file + ' could not be read: ' + $_.Exception.Message) }
        }
    }

    # what kind of computer it is
    $about = New-Object Collections.Generic.List[string]
    $about.Add('OpenTTD Together, log of ' + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss')); $about.Add('PowerShell ' + $PSVersionTable.PSVersion)
    # since version 5.1 each version has a folder of its own for its languages
    $words = @(Get-ChildItem -LiteralPath $game -Filter 'lang' -Directory | Get-ChildItem -Recurse -Filter 'english.lng' -File | ForEach-Object { $_.FullName.Substring($game.TrimEnd('\', '/').Length + 1) }); if ($words.Count -eq 0) { $words = @('lang\english.lng') }
    foreach ($name in @('openttd-together.exe', 'baseset\toolbar_icons.grf', 'baseset\loading_screen.dat', 'baseset\CZTR_Rails_hall_end.grf', 'baseset\CZTR_Rails_depots.grf', 'baseset\OpenGFX2_depots.grf', 'baseset\headquarters.grf', 'baseset\ships.grf', 'baseset\trees.grf', 'baseset\cargo_icons.grf', 'baseset\zoning_squares.grf', 'baseset\painted_faces.dat', 'baseset\tunnel_mouths.grf', 'baseset\tunnel_mouths.dat', 'baseset\ground_grass.dat', 'baseset\ground_sand.dat', 'baseset\ground_snow.dat', 'baseset\excavation_floor.dat') + $words) {
        $path = Join-Path $game $name
        if (Test-Path -LiteralPath $path) { $about.Add(('{0}  {1:N0} bytes  SHA-256 {2}' -f $name, (Get-Item -LiteralPath $path).Length, (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLower())) } else { $about.Add($name + ' IS MISSING') }
    }
    $about.Add('Drive of the game: ' + [IO.Path]::GetPathRoot($game)); try { $d = New-Object IO.DriveInfo ([IO.Path]::GetPathRoot($game)); $about.Add(('Free: {0:N1} GB of {1:N1} GB, {2}' -f ($d.AvailableFreeSpace / 1GB), ($d.TotalSize / 1GB), $d.DriveFormat)) } catch {}
    foreach ($ask in @{ class = 'Win32_OperatingSystem'; what = 'Caption', 'Version', 'OSLanguage', 'TotalVisibleMemorySize', 'FreePhysicalMemory' }, @{ class = 'Win32_Processor'; what = 'Name', 'NumberOfCores', 'NumberOfLogicalProcessors' },
        @{ class = 'Win32_VideoController'; what = 'Name', 'DriverVersion', 'DriverDate', 'CurrentHorizontalResolution', 'CurrentVerticalResolution', 'CurrentRefreshRate' }) {
        try { foreach ($thing in @(Get-CimInstance -ClassName $ask.class)) { $about.Add($ask.class.Substring(6) + ': ' + ((@($ask.what) | ForEach-Object { $_ + ' ' + $thing.$_ }) -join ', ')) } } catch { $about.Add($ask.class.Substring(6) + ': not known') }
    }
    # the last faults of the program that Windows itself has written down
    try {
        $faults = @(Get-WinEvent -FilterHashtable @{ LogName = 'Application'; ProviderName = 'Application Error', 'Application Hang', 'Windows Error Reporting' } -MaxEvents 200 -ErrorAction Stop | Where-Object { $_.Message -match 'openttd' } | Select-Object -First 5)
        foreach ($f in $faults) { $about.Add(''); $about.Add('Windows, ' + $f.TimeCreated.ToString('yyyy-MM-dd HH:mm:ss') + ', ' + $f.ProviderName); $about.Add($f.Message) }
    } catch {}
    [IO.File]::WriteAllLines((Join-Path $box 'computer.txt'), $about.ToArray())

    # The name of the Windows account is in many paths, and nobody needs it. Byte by byte, so that a text stays as it is whatever letters it is written in.
    $home_ = [Environment]::GetFolderPath('UserProfile'); $bytes = [Text.Encoding]::GetEncoding(28591)
    if ($home_ -ne '') {
        $names = @($home_, $home_.Replace('\', '/'), $home_.Replace('\', '\\')) | ForEach-Object { $bytes.GetString([Text.Encoding]::UTF8.GetBytes($_)) }
        foreach ($file in @(Get-ChildItem -LiteralPath $box -File | Where-Object { @('.log', '.txt', '.cfg') -contains $_.Extension })) {
            $text = $bytes.GetString([IO.File]::ReadAllBytes($file.FullName)); $clean = $text; foreach ($name in $names) { $clean = $clean.Replace($name, 'C:\Users\...') }
            if ($clean -cne $text) { [IO.File]::WriteAllBytes($file.FullName, $bytes.GetBytes($clean)) }
        }
    }

    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip }
    [IO.Compression.ZipFile]::CreateFromDirectory($box, $zip, [IO.Compression.CompressionLevel]::Optimal, $false)
    Remove-Item -LiteralPath $box -Recurse -Force
    Write-Host ''
    if ($taken -eq 0) { Write-Host ' There is no log yet. Start the game once, then this once more.' -ForegroundColor Yellow }
    Write-Host (' Done: ' + $zip) -ForegroundColor Green; Write-Host (' {0:N1} MB. Send this one file to whoever gave you the game, and write what you did last.' -f ((Get-Item -LiteralPath $zip).Length / 1MB))
    Write-Host ' Addresses, passwords and invite codes are not in it. The names of players and companies can be.'; Write-Host ''
    if (-not $Quiet) { try { Start-Process explorer.exe ('/select,"' + $zip + '"') } catch {}; [void](Read-Host ' Press Enter to close this window') }
    exit 0
} catch {
    Write-Host ''; Write-Host (' That did not work: ' + $_.Exception.Message) -ForegroundColor Red
    Write-Host ' Send the files crash*.log, crash*.sav and session*.log from the folder of the game instead.'; exit 1
}
