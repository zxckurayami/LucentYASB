# Shared by Install.ps1 and Restore.ps1. Keep the UTF-8 BOM for Windows PowerShell 5.1.
Set-StrictMode -Version 2.0

function Get-LucentText([string]$Ru, [string]$En) {
    if ($Language -eq 'ru') { return $Ru }
    return $En
}

function Find-LucentYasb {
    $command = Get-Command yasb.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($command) { return $command.Source }
    foreach ($folder in @("$env:ProgramFiles\YASB", "$env:LOCALAPPDATA\Programs\YASB")) {
        if ([IO.File]::Exists("$folder\yasb.exe")) { return "$folder\yasb.exe" }
    }
    throw (Get-LucentText 'Установите YASB и повторите запуск.' 'Install YASB first and try again.')
}

function Get-LucentProcess([string]$Name) {
    Get-Process -Name $Name -ErrorAction SilentlyContinue |
        Where-Object { $_.SessionId -eq [Diagnostics.Process]::GetCurrentProcess().SessionId }
}

function Stop-LucentApp([string]$Command, [string]$Argument, [array]$Processes) {
    if (!$Processes.Count) { return }
    $ctl = Start-Process -FilePath $Command -ArgumentList $Argument -WindowStyle Hidden -PassThru
    if (!$ctl.WaitForExit(12000)) {
        throw (Get-LucentText "Нет ответа от $Command" "No response from $Command")
    }
    foreach ($app in $Processes) {
        if (!$app.HasExited -and !$app.WaitForExit(12000)) {
            throw (Get-LucentText 'Закройте YASB вручную и повторите запуск.' 'Close YASB manually and try again.')
        }
    }
}

function Start-LucentYasb([string]$Path) {
    $app = Start-Process -FilePath $Path -WorkingDirectory ([IO.Path]::GetDirectoryName($Path)) -WindowStyle Hidden -PassThru
    if ($app.WaitForExit(1500)) {
        throw (Get-LucentText 'YASB завершил работу при запуске.' 'YASB exited during startup.')
    }
}

function Get-LucentHash([string]$Path) {
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
}

function Save-LucentBackup($Targets, [string]$Folder, [bool]$WasRunning) {
    $null = [IO.Directory]::CreateDirectory($Folder)
    $hashes = [ordered]@{}
    foreach ($name in $Targets.Keys) {
        $file = $Targets[$name]
        $hashes[$name] = $null
        if (![IO.File]::Exists($file)) { continue }
        $copy = Join-Path $Folder $name
        [IO.File]::Copy($file, $copy, $false)
        $hashes[$name] = Get-LucentHash $copy
        if ($hashes[$name] -ne (Get-LucentHash $file)) {
            throw (Get-LucentText "Файл изменился во время копирования. $file" "File changed while backing up. $file")
        }
    }
    $manifest = [ordered]@{ Running = $WasRunning; Files = $hashes } | ConvertTo-Json -Depth 4
    [IO.File]::WriteAllText((Join-Path $Folder 'manifest.json'), $manifest)
}

function Read-LucentBackup($Targets, [string]$Folder) {
    $manifest = [IO.File]::ReadAllText((Join-Path $Folder 'manifest.json')) | ConvertFrom-Json
    if ($manifest.Running -isnot [bool]) { throw "Invalid manifest.json in $Folder" }
    $files = @{}
    # Only the three known names are accepted. A missing file is distinct from an empty file.
    foreach ($name in $Targets.Keys) {
        $hash = $manifest.Files.$name
        if ($null -eq $hash) { continue }
        $copy = Join-Path $Folder $name
        if ($hash -notmatch '^[a-f0-9]{64}$' -or ![IO.File]::Exists($copy) -or (Get-LucentHash $copy) -ne $hash) {
            throw (Get-LucentText "Повреждена резервная копия. $copy" "Backup missing or damaged. $copy")
        }
        $files[$name] = $copy
    }
    return @{ Files = $files; Running = $manifest.Running }
}

function Set-LucentFiles($Targets, $Source) {
    foreach ($name in $Targets.Keys) {
        $file = $Targets[$name]
        if (!$Source.ContainsKey($name)) {
            # The original profile lacked this file. A fresh backup holds the current version.
            if ([IO.File]::Exists($file)) { Remove-Item -LiteralPath $file -ErrorAction Stop }
            continue
        }
        $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($file))
        [IO.File]::Copy($Source[$name], $file, $true)
        if ((Get-LucentHash $file) -ne (Get-LucentHash $Source[$name])) {
            throw (Get-LucentText "Не удалось проверить копию. $file" "Failed to verify copied file. $file")
        }
    }
}

function Invoke-LucentSetup([string]$Language, [switch]$Restore) {
    $config = Join-Path $env:USERPROFILE '.config\yasb'
    $data = Join-Path $env:USERPROFILE '.config\LucentYASB'
    $pointer = Join-Path $data 'original.txt'
    if ($env:YASB_CONFIG_HOME -and [IO.Path]::GetFullPath($env:YASB_CONFIG_HOME).TrimEnd('\') -ne $config) {
        throw (Get-LucentText 'Для установки требуется стандартная папка YASB. Проверьте YASB_CONFIG_HOME.' 'Setup needs the default YASB directory. Check YASB_CONFIG_HOME.')
    }
    $helper = "$config\LiquidGlass\YasbDesktopGlass.exe"
    $targets = [ordered]@{
        'YasbDesktopGlass.exe' = $helper
        'styles.css' = "$config\styles.css"
        'config.yaml' = "$config\config.yaml"
    }
    $lock = [Threading.Mutex]::new($false, 'Local\LucentYASB.Setup')
    $held = $false
    try {
        try { $held = $lock.WaitOne(0) } catch [Threading.AbandonedMutexException] { $held = $true }
        if (!$held) { throw (Get-LucentText 'Установщик уже запущен.' 'Setup is already running.') }
        $original = $null
        if ([IO.File]::Exists($pointer)) {
            $original = [IO.File]::ReadAllText($pointer).Trim()
            if ($original -notmatch '^\d{8}-\d{6}-\d{3}$') { throw "Invalid original.txt in $data" }
            $previous = Read-LucentBackup $targets "$data\backups\$original"
        }
        if ($Restore) {
            if (!$original) { throw (Get-LucentText 'Нет активной установки LucentYASB.' 'No LucentYASB installation to restore.') }
            $source = $previous.Files
            $start = $previous.Running
        } else {
            $source = @{
                'config.yaml' = "$PSScriptRoot\themes\$Language\config.yaml"
                'styles.css' = "$PSScriptRoot\themes\$Language\styles.css"
                'YasbDesktopGlass.exe' = "$PSScriptRoot\bin\YasbDesktopGlass.exe"
            }
            foreach ($file in $source.Values) {
                if (![IO.File]::Exists($file) -or (Get-Item -LiteralPath $file).Length -eq 0) {
                    throw (Get-LucentText "Распакуйте весь ZIP из Releases. Отсутствует $file" "Extract the complete release ZIP. Missing $file")
                }
            }
            $start = $true
        }
        $yasb = Find-LucentYasb
        $cli = Join-Path ([IO.Path]::GetDirectoryName($yasb)) 'yasbc.exe'
        $apps = @(Get-LucentProcess 'yasb')
        $helpers = @(Get-LucentProcess 'YasbDesktopGlass')
        if (@($apps | Where-Object { $_.Path -ne $yasb }).Count -or @($helpers | Where-Object { $_.Path -ne $helper }).Count) {
            throw (Get-LucentText 'Запущена другая копия YASB. Закройте её и повторите запуск.' 'Close the other copy of YASB and try again.')
        }
        if ($apps.Count -and ![IO.File]::Exists($cli)) { throw "Missing $cli" }
        foreach ($file in $targets.Values) {
            if (Test-Path -LiteralPath $file) {
                $item = Get-Item -LiteralPath $file -Force
                if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]'ReparsePoint, ReadOnly')) {
                    throw (Get-LucentText "Для замены нужен обычный файл с доступом на запись. $file" "Expected a writable, regular file. $file")
                }
            }
        }

        $id = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
        $backup = "$data\backups\$id"
        $wasRunning = ($apps.Count + $helpers.Count) -gt 0
        Save-LucentBackup $targets $backup $wasRunning
        Write-Host (Get-LucentText "Резервная копия — $backup" "Backup saved to $backup")
        $changed = $false
        try {
            # DesktopGlass follows YASB's process handle and exits on a normal stop.
            # Only send --exit to a surviving instance (e.g. during fullscreen).
            Stop-LucentApp $cli 'stop' $apps
            $remaining = @($helpers | Where-Object { !$_.HasExited -and !$_.WaitForExit(2000) })
            Stop-LucentApp $helper '--exit' $remaining
            $changed = $true
            if (!$original) { [IO.File]::WriteAllText($pointer, $id) }
            Set-LucentFiles $targets $source
            if ($Restore) { Remove-Item -LiteralPath $pointer }
            if ($start) { Start-LucentYasb $yasb }
        } catch {
            $failure = $_
            if ($changed) {
                $snapshot = Read-LucentBackup $targets $backup
                Set-LucentFiles $targets $snapshot.Files
                if ($original) { [IO.File]::WriteAllText($pointer, $original) }
                elseif ([IO.File]::Exists($pointer)) { Remove-Item -LiteralPath $pointer }
            }
            if ($wasRunning -and !(Get-LucentProcess 'yasb')) { Start-LucentYasb $yasb }
            throw $failure
        }
        if ($Restore) { Write-Host (Get-LucentText 'Предыдущая конфигурация YASB восстановлена.' 'Previous YASB configuration restored.') }
        else { Write-Host (Get-LucentText 'Тема LucentYASB установлена.' 'LucentYASB installed.') }
    } finally {
        if ($held) { $lock.ReleaseMutex() }
        $lock.Dispose()
    }
}
