# Нижняя панель Windows 11 в стиле LiquidGlass2

[English](README.en.md) · [К LucentYASB](../../README.md) · [Открыть JSON](LiquidGlass2.json)

Эта настройка придаёт панели задач Windows тот же стеклянный вид, что и у LucentYASB. Если в Windows включены виджеты, погода будет слева. Часы и системные значки сдвинутся к правому краю. Чтобы значки приложений были по центру, выберите центральное выравнивание панели задач в параметрах Windows.

Windhawk нужен только для нижней панели. Верхняя панель LucentYASB работает и без него.

## 1. Установите модификацию

1. Скачайте и установите [Windhawk](https://windhawk.net/).
2. Откройте **Обзор** и найдите [Windows 11 Taskbar Styler](https://windhawk.net/mods/windows-11-taskbar-styler).
3. Откройте карточку модификации, нажмите **Установить** и убедитесь, что она включена.

Если модификация уже установлена, сразу откройте её карточку.

## 2. Сохраните прежние настройки и выберите тему

1. Откройте **Дополнительно → Настройки модификации**. Если поле пустое, нажмите **Загрузить**. Скопируйте всё содержимое поля в Блокнот и сохраните файл. Он пригодится для возврата к прежнему оформлению.
2. На вкладке **Настройки** выберите тему **LiquidGlass2** и нажмите **Сохранить настройки**. Если в списке есть только старая версия `LiquidGlass (Legacy)`, проверьте наличие обновлений для Windows 11 Taskbar Styler.

## 3. Замените настройки модификации

1. Нажмите кнопку копирования в правом верхнем углу блока ниже. Можно также открыть [LiquidGlass2.json](LiquidGlass2.json) и скопировать текст от первой `{` до последней `}` включительно.
2. Вернитесь в **Дополнительно → Настройки модификации**. Щёлкните внутри поля, нажмите **Ctrl + A**, затем **Ctrl + V**. Этот шаг заменит все прежние настройки этой модификации.
3. Нажмите **Сохранить** под полем. Нижняя панель должна принять вид LiquidGlass2.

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

## Как вернуть прежнюю панель

Откройте **Дополнительно → Настройки модификации**, замените содержимое поля текстом из сохранённого файла и нажмите **Сохранить**. Чтобы временно убрать оформление, выключите **Windows 11 Taskbar Styler** в Windhawk. Верхняя панель LucentYASB продолжит работать.
