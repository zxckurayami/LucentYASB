# Style the Windows 11 taskbar with LiquidGlass2

[Русский](README.md) · [Back to LucentYASB](../../README.en.md) · [Open JSON](LiquidGlass2.json)

Give the Windows taskbar the same glass finish as LucentYASB. If Windows Widgets are enabled, the weather appears on the left. The clock and system tray sit near the right edge. To center your app icons, choose centered taskbar alignment in Windows Settings.

Windhawk is optional. You only need it to style the Windows taskbar at the bottom of your screen.

## 1. Install the mod

1. Download and install [Windhawk](https://windhawk.net/).
2. Open **Explore** and search for [Windows 11 Taskbar Styler](https://windhawk.net/mods/windows-11-taskbar-styler).
3. Open the mod's page, click **Install** and make sure the mod is enabled.

If the mod is already installed, go straight to its page.

## 2. Back up your settings and select the theme

1. Open **Advanced → Mod settings**. If the box is empty, click **Load**. Copy everything in the box into Notepad and save the file so you can restore your previous setup.
2. On the **Settings** tab, select **LiquidGlass2** as the theme and click **Save settings**. If you only see the older `LiquidGlass (Legacy)` option, check for updates to Windows 11 Taskbar Styler.

## 3. Replace the mod settings

1. Use the copy button in the upper-right corner of the code block below. You can also open [LiquidGlass2.json](LiquidGlass2.json) and copy everything from the first `{` through the last `}`, including both braces.
2. Return to **Advanced → Mod settings**. Click inside the box, press **Ctrl + A**, then **Ctrl + V**. This replaces all previous settings for this mod.
3. Click **Save** below the box. The Windows taskbar should now use LiquidGlass2.

```json
{
  "theme": "LiquidGlass2",
  "styleConstants[0]": "",
  "controlStyles[0].target": "Taskbar.TaskbarFrame",
  "controlStyles[0].styles[0]": "ActualWidth=>taskbarFrameWidth",
  "controlStyles[1].target": "Taskbar.AugmentedEntryPointButton#AugmentedEntryPointButton > Taskbar.TaskListButtonPanel#ExperienceToggleButtonRootPanel",
  "controlStyles[1].styles[0]": "HorizontalAlignment=Left",
  "controlStyles[1].styles[1]": "Width=200",
  "controlStyles[1].styles[2]": "Margin={{12-(containerGridWidth-taskbarFrameWidth)/2-41}},0,0,0",
  "controlStyles[2].target": "SystemTray.SystemTrayFrame",
  "controlStyles[2].styles[0]": "HorizontalAlignment=Right",
  "controlStyles[2].styles[1]": "Margin=0,0,12,0",
  "themeResourceVariables[0]": "",
  "clickThroughTaskbar": 0,
  "xamlDiagnosticsHandling": "alert",
  "controlStyles[3].target": "SystemTray.OmniButton#ControlCenterButton > Grid > ContentPresenter > ItemsPresenter > StackPanel > ContentPresenter[2] > SystemTray.IconView > Grid > Grid",
  "controlStyles[3].styles[0]": "Visibility=Visible",
  "controlStyles[4].target": "SystemTray.OmniButton#ControlCenterButton > Grid > ContentPresenter > ItemsPresenter > StackPanel > ContentPresenter[2] > SystemTray.IconView > * > Microsoft.UI.Xaml.Controls.AnimatedVisualPlayer#LottieIcon",
  "controlStyles[4].styles[0]": "Visibility=Visible",
  "controlStyles[5].target": "Taskbar.AugmentedEntryPointButton#AugmentedEntryPointButton, Taskbar.AugmentedEntryPointButton#AugmentedEntryPointButton > Taskbar.TaskListButtonPanel#ExperienceToggleButtonRootPanel",
  "controlStyles[5].styles[0]": "RenderTransform:=<TranslateTransform X=\"0\" Y=\"0\"/>"
}
```

## Restore your previous taskbar

Open **Advanced → Mod settings**, replace the contents of the box with the text from your backup and click **Save**. To temporarily turn off the styling, disable **Windows 11 Taskbar Styler** in Windhawk. The LucentYASB bar at the top will keep working.
