<img width="256" height="256" alt="LucentYASB" src="logo/icons/512.png" />

# LucentYASB

**Current version 1.0.0**

[Русский](README.md)

LucentYASB is a Liquid Glass theme for [YASB](https://github.com/amnweb/yasb). Four groups along the top of your primary display show the time, system load and network speed, with shortcuts to files, clipboard history and audio controls.

![LucentYASB with search, calendar, performance indicators and sound controls](docs/images/pearl/en-hero.png)

**[Download for Windows 11 x64](https://github.com/zxckurayami/LucentYASB/releases/download/v1.0.0/LucentYASB-1.0.0-windows-x64.zip)** · [SHA-256](https://github.com/zxckurayami/LucentYASB/releases/download/v1.0.0/LucentYASB-1.0.0-windows-x64.zip.sha256) · [All releases](https://github.com/zxckurayami/LucentYASB/releases)

## What's new in 1.0.0

In this first release, all four groups, widget menus and YASB tooltips share the calendar's transparency, blur and fine outline. The wallpaper shows through, so the tint can look different across the screen.

<img src="docs/images/pearl/en-day.png" width="462" alt="Calendar popup" />
<img src="docs/images/pearl/en-processor.png" width="368" alt="CPU usage graph" />

The bar follows the Windows taskbar as it slides in and out, including when [Windhawk](https://windhawk.net/) controls auto-hide. At sign-in, LucentYASB rechecks the taskbar position while the desktop loads. The calendar and performance indicators move to a second row when space is tight.

**[Style the Windows 11 taskbar with LiquidGlass2](docs/windhawk/README.en.md)** · [Release notes](docs/releases/1.0.0.md) · [Changelog](CHANGELOG.md)

## Features

| Group | Controls |
| --- | --- |
| Shortcuts | Open Search, File Explorer, Downloads or screen capture. Separate buttons open clipboard history and a color picker with HEX, RGB and HSL support. |
| Calendar and media | Click the date to open the calendar. Right-click to change the date format. The player appears beside the clock during playback. |
| CPU, GPU, RAM and network | Click a reading to see its graph. Right-click a hardware reading to open Task Manager or right-click network speed to see today's data totals. |
| Audio and system | Click the microphone or speaker to pick a device. Right-click to mute or unmute. Windows notifications and Quick Settings are on the right. |

After three seconds of fullscreen activity on the primary display, DesktopGlass asks YASB to quit. DesktopGlass stays running and starts YASB again once the app leaves fullscreen and the taskbar returns.

## Download and install

1. Install [YASB 2.0.9](https://github.com/amnweb/yasb/releases/tag/v2.0.9) on Windows 11 x64. The theme installer uses the default `%USERPROFILE%\.config\yasb` folder.
2. Download [LucentYASB-1.0.0-windows-x64.zip](https://github.com/zxckurayami/LucentYASB/releases/download/v1.0.0/LucentYASB-1.0.0-windows-x64.zip). If Windows blocks the files, check the source and checksum, then select **Unblock** in the trusted ZIP's properties. Extract the entire archive.
3. Run `Install-EN.cmd` for English or `Install-RU.cmd` for Russian. Setup backs up your current files and starts YASB. Run the other installer to switch languages.
4. To start at sign-in, select **Enable Autostart** in the YASB tray menu. DesktopGlass starts with the theme. Press **Win + V** to turn on clipboard history if it is disabled.

System windows keep the Windows theme and language. YASB supplies some Quick Launch and network labels in both versions.

### Windows 11 taskbar

To match your Windows taskbar to LucentYASB, install **Windows 11 Taskbar Styler** in Windhawk and select **LiquidGlass2**. This step is optional. The LucentYASB installer leaves your Windhawk settings untouched.

[Step-by-step Windhawk guide](docs/windhawk/README.en.md) · [Ready-to-use JSON](docs/windhawk/LiquidGlass2.json)

### Restore your previous YASB bar

Run `Restore.cmd` from the extracted archive. This restores the files you had before the first install, even if you switched languages. Backups are stored in `%USERPROFILE%\.config\LucentYASB\backups`.

## Technologies

- YASB, YAML and Qt style sheets for the widgets and popups.
- DesktopGlass, written in C++20 with Win32 and Windows Composition, for backdrop blur, outlines and animation.
- PowerShell for setup, restore and packaging.

## Build from source

Install Visual Studio Build Tools with MSVC x64 and the Windows SDK. Run these commands in PowerShell from the repository root.

```powershell
.\build.ps1
.\scripts\package.ps1
```

The ZIP and SHA-256 file appear in `dist`. To check both themes and the ZIP contents, use Python and PyYAML.

```powershell
python -m pip install PyYAML
python tests/verify.py --package dist/LucentYASB-1.0.0-windows-x64.zip
```
