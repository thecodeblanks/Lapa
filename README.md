# Lapa

**A living winter village on your Windows desktop.**

<a href="https://buymeacoffee.com/codeblanks"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" alt="Buy CodeBlanks a coffee" height="50"></a>

Snow falls on your desktop and settles on window tops and the taskbar. Small pixel people move in, build igloos, light campfires, dig tunnels for treasure and throw snowballs. Over time they invent ways to get from window to window and from one monitor to the next: rope lines, catapults, cable cars and lifts.

![Lapa on two monitors, joined by a cable car](docs/screenshots/mockup.png)

<table>
<tr>
<td><img src="docs/screenshots/left.png" alt="Left monitor: people on a window, a catapult, a lift and igloos"></td>
<td><img src="docs/screenshots/main.png" alt="Main monitor: snow on a window, a lift cabin and the village"></td>
</tr>
</table>

## Download

Get `Lapa-0.1.0-win-x64.zip` from [Releases](https://github.com/thecodeblanks/Lapa/releases), unzip it anywhere and run `Lapa.exe`. Keep all the files together.

**Lapa needs the [.NET 8 Desktop Runtime (x64)](https://dotnet.microsoft.com/download/dotnet/8.0).** If it is missing, Windows will ask you to install it the first time you open the app.

## Snow

- Falling and settling snow comes from [Sugrob](https://github.com/niazlv/sugrob)'s simulation.
- Snow builds up on window tops and the taskbar, slides off steep piles and forms drifts in the wind. In a blizzard the drifts grow huge.
- No snow falls in front of windows. It lands on the top edge and pours off the sides.
- Moving a window carries its snow with it. When a window is closed or minimised, its snow falls to whatever is below.
- One world spans all your monitors, even at mixed DPI and with monitors at negative coordinates. Snowballs and people cross from one screen to the next.

## The village

- **Building:** people cut snow blocks and build up to three igloos on levelled ground. Then they add lanterns, a smoking chimney and a flag.
- **The campfire:**
  - Snow and wind weaken it. If it goes out, they move it somewhere drier, preferably under a window.
  - People carry logs to it and warm their hands at it.
- **Tunnels and treasure:** a digger heaps up a drift, then crawls into it and digs a real tunnel with a roof. At the end there is a chest, which may hold:
  - a shovel, which makes digging faster;
  - a snowball blaster;
  - old gears, which speed up their inventions.
- **Inventions:** these unlock with time and treasure:
  1. A rope swung across to the next window. If someone on the other side catches it, they build a cable car.
  2. Catapults that throw the rope across wide gaps, even from one monitor to another.
  3. Permanent lifts on the sides of windows.

  Ladders put up where one monitor's floor is higher than the next stay standing.
- **Play:**
  - snowball fights in teams, with a proper throwing arc;
  - sledging, snowmen, a decorated Christmas tree, snow angels and hot drinks;
  - a sparrow and a cat.

  Sometimes someone with a blaster goes a little wild and pelts everyone, the mouse cursor included. Nobody gets hurt; they just fall over.
- **You and the village:**
  - People wave at your cursor and sometimes throw snowballs at it.
  - A fast sweep of the mouse knocks them over, and they may hold a grudge.
  - Hold **Ctrl+Alt** to put on a mitten: scoop up snow, pack it and throw it, or pick people up.
- **Evenings and New Year:** evenings bring lanterns and warm igloo light. On January 1 at midnight there are fireworks.

## Using it

Lapa lives in the notification area.

- **Left-click** the snowflake to start or stop the snow.
- **Right-click** for intensity, visitors, visibility, clearing the snow, sound, start with Windows, and About.
- **Ctrl+Alt+S** hides or shows everything.

The overlay never takes your clicks, and it fades away for full-screen apps. Menus are in Turkish and English. Sound is off by default; when it is on, every sound is synthesised in code.

## Build

You need:

- Visual Studio 2026 with the C++ desktop workload, the Windows SDK and the .NET 8 SDK;
- the [Swift toolchain for Windows](https://www.swift.org/install/windows/) (`winget install Swift.Toolchain`), which builds Sugrob's core.

```
msbuild Lapa.slnx /restore /p:Configuration=Release /p:Platform=x64
```

The program is in `Lapa\bin\Release\net8.0-windows\Lapa.exe`.

The project has three parts:

| Folder | What it is |
| --- | --- |
| `Lapa/` | C# WinForms tray app |
| `lapa_native/` | C++20 Direct3D 11 and DirectComposition overlay: the village, people and drawing |
| `snow_core/` | Sugrob's Swift snow core, built into `snow_core.dll` |

Run the headless simulation tests with:

```
powershell -File tests/run.ps1
```

These environment variables help with development:

- `LAPA_DEMO=1` makes everything happen faster: inventions in a minute or two, quick villages, lifts and chests.
- `LAPA_PROFILE=1` writes frame timings to `%TEMP%\lapa_profile.txt`.
- `LAPA_NEWYEAR=1` starts the New Year fireworks now.

## Türkçe

Lapa, Windows masaüstüne kar yağdıran ve küçük bir kış köyü kuran bir uygulama. Kar pencerelerin üstünde ve görev çubuğunda birikir. Piksel insanlar iglo yapar, ateş yakar, tünel kazıp hazine bulur ve kartopu oynar. Zamanla halat, mancınık, teleferik ve asansör yapıp pencereler ve monitörler arasında geçerler. Tepsideki kar tanesine sol tıklayınca kar başlar ya da durur, sağ tıklayınca ayarlar açılır.

[Releases](https://github.com/thecodeblanks/Lapa/releases) sayfasından `Lapa-0.1.0-win-x64.zip` dosyasını indirin, istediğiniz yere çıkarın ve `Lapa.exe`'yi çalıştırın. Dosyaları birbirinden ayırmayın. Lapa için [.NET 8 Desktop Runtime (x64)](https://dotnet.microsoft.com/download/dotnet/8.0) gerekir.

## Thanks

- [Sugrob](https://github.com/niazlv/sugrob) by niazlv: Lapa's falling and settling snow is Sugrob's simulation core and snow shaders, and Lapa's people are drawn after its pixel characters.
- [deskloaf-windows](https://github.com/muhammedturan65/deskloaf-windows) by muhammedturan65: Lapa finds the windows to put snow on the way deskloaf does.

<details>
<summary>Sugrob's license (the snow core in <code>snow_core/</code> and the snow shaders)</summary>

```
MIT License

Copyright (c) 2026 niazlv

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

</details>

## Support

If Lapa made you smile, star this repository or buy CodeBlanks a coffee. It helps keep Lapa going.

<a href="https://buymeacoffee.com/codeblanks"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" alt="Buy CodeBlanks a coffee" height="50"></a>

## License

MIT, see [LICENSE](LICENSE).
