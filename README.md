<h1 align="center">FH1Autoshow – manufacturer select for Forza Horizon 2</h1>

A **manufacturer select** screen for **Forza Horizon 2** on PC (Azimuth), in the style of the Autoshow in the first
Forza Horizon. The Autoshow (Buy Car), My Cars and the pre-race car picker open with a row of brand logos; pick a brand
and you get the game's **original car page** (big preview, stats, price) with a carousel-style row of that brand's cars.

GridCarMenu is a mod for the [FH2 Mod Platform](https://github.com/Trinculo54/fh2-mod-platform). This edition is based on
[FH2-GridCarMenu](https://github.com/qiangqiang101/FH2-GridCarMenu) by qiangqiang101.

> **Status: experimental.** It has been tested on a few screens (Buy Car, My Cars) and is still being adjusted.
> If something looks or behaves wrong, please report it with a screenshot and your `platform.log`.

## Features

- **Manufacturer select.** A single row of brand tiles: the logo on a dark, translucent background, scrolling sideways.
  Brands come in the game's own order (A–Z), and the logos keep their proportions.
- **Cars available.** The number of cars of the selected brand is shown under the row on the right
  (for example `12 AVAILABLE`), white on the same translucent background. It follows the game's language
  (see [Languages](#languages)).
- **The original car page.** Choosing a brand opens the game's own page: the logo, the car in big, its class, drivetrain
  and stats. Below it is a row of white tiles, like the game's carousel, with **only the cars of that brand**.
- **A and B to move between the two screens.** A on a brand opens its cars; B goes back to the brands. B on the brand
  row leaves the screen as usual. LB and RB are turned off (you no longer need them to jump between manufacturers).
- **Special tiles.** The Buy car / Rental cars buttons of the race car picker and the Autoshow's Recommended cars each
  get a tile of their own in the brand row.
- **Your current car has its own tile.** In My Cars the brand row has a tile with the steering wheel icon for the
  current car, next to its brand's tile. My Cars opens with it selected, and A on it shows the car.
- **Back from buying.** When you leave a car's purchase screen in the Autoshow you come back to that brand's
  cars, not to the brand row.
- **No brands, no menu.** If the list isn't sorted by manufacturer (X to sort), there are no brands to show: you get
  the original page with all the cars in the row, as in the base game. Sorting by manufacturer again brings the menu back.

## Controls

| Where | Button | Does |
|---|---|---|
| Brand row | D-pad / left stick (left, right) | Move between brands |
| Brand row | **A** | Open the selected brand's cars |
| Brand row | **B** | Leave the screen (as before) |
| Car row | D-pad / left stick (left, right) | Move between the brand's cars |
| Car row | **A** | Select the car (as before) |
| Car row | **B** | Back to the brands |
| Both | X, Y | Sort, filter (as before) |
| Both | Right stick | Switch the stats between bars and numbers |
| Both | LB / RB | Nothing |

The game's own stats toggle on D-pad up / down is moved to the right stick, as in the original GridCarMenu.

## Updates

In the Mods menu it is called **FH1Autoshow**, version 1.0.3. This edition is not tied to the original GridCarMenu: it doesn't check for updates and doesn't use the
original's GitHub repository, so the Mod Platform shouldn't ask you to update it.

## Installing

You need Azimuth and the FH2 Mod Platform.

1. Put `FH1Autoshow.dll` in `fh2-mods`, in your Azimuth folder (the one with `azimuth.exe`).
2. **Remove any other copy of GridCarMenu** (for example the original one) from `fh2-mods`. Two copies would both replace
   the same page and hook the same functions, which can crash the game. The file name doesn't matter; only one should be there.
3. Start the game and open the Autoshow.

To remove it, delete `fh2-mods\FH1Autoshow.dll` (and `fh2-mods\FH1Autoshow.ini` if there is one).

## Settings

In game: **Pause > MODS > YOUR MODS > FH1Autoshow** has a switch to turn the mod off (it takes effect after a restart).
The rest is in `fh2-mods\FH1Autoshow.ini`, which is created the first time the mod saves a setting:

```ini
[FH1Autoshow]
Enabled=1
CmdSelect=18
CmdBack=45
LogCommands=1
Language=
```

| Key | Default | What it is |
|---|---|---|
| `Enabled` | `1` | `0` turns the mod off. |
| `CmdSelect` | `18` | The game's command id for **A** (0x12). `0` turns A off, and LB / RB then enter a brand instead. |
| `CmdBack` | `45` | The game's command id for **B** (0x2D). `0` turns B off, and LB then goes back to the brands. |
| `LogCommands` | `1` | `1` writes the id of each button pressed on the car page to `platform.log`. Useful if A or B don't work. |
| `Language` | auto | Empty: the "available" label follows the game's language. A two-letter code (`es`, `fr`, ...) forces the label's language. |

### If A or B don't work

The ids are the game's internal ones and may differ between game versions. With `LogCommands=1`, press A on a brand and B
on a brand's cars, then open `fh2-mods\platform.log` and look for lines like:

```
[FH1Autoshow] command 0x12 (18) pressed on CarSelectBuy [the page] (the brand menu)
```

The number in brackets is the one for `CmdSelect` / `CmdBack`. (Only commands that reach the page itself, marked
`[the page]`, are used; popups get their own.)

## Languages

Brand names and the game's own labels (Recommended, Buy car, Rental cars, ...) come from the game, so they follow its
language. The `AVAILABLE` label is the mod's own text (`l10n/*.po`), in the game's language as the platform reports it (not
Windows'): English, Spanish (Spain and Mexico), French, German, Italian, Portuguese (Brazil), Dutch, Polish, Russian,
Japanese, Korean and Traditional Chinese. Anything else shows English, unless `Language=` in the INI forces one of the
older two-letter translations (also Swedish, Danish, Norwegian, Finnish, Czech, Hungarian, Turkish and Simplified Chinese).
The translations haven't been checked by native speakers; corrections are welcome.

## How it works

The Autoshow, My Cars and the race car picker all use one page, `UI\Scenes\Anthem\A_CarSelect.xaml`. The mod replaces it
(the replacement is built into the DLL) with the game's own page plus two lists of tiles:

- **BrandGrid**, the brand row: one tile per brand, for the first car of each run of one make.
- **CarRow**, the car row: only the cars of the chosen brand.

The page's own list stays, invisible, and keeps the input and the selection that both lists follow. The mod hooks the
panel that lays the tiles out, so a brand's other cars take no room in the brand row, and the command dispatcher for
A, B and the shoulder buttons. All of it is in `src/layout.cpp` and `src/gridcarmenu.cpp`.

## Building

Fork the repository, open **Actions > Build > Run workflow**, and download `FH1Autoshow.dll` from the finished run
(the artifact is a zip with `fh2-mods/FH1Autoshow.dll`). To build locally you need a clang-based MinGW toolchain
(llvm-mingw) and CMake; see `CMakeLists.txt`.

`xaml/A_CarSelect.xaml` is generated from the game's own page:

```
python tools/gen_carselect.py <the game's A_CarSelect.xaml> xaml/A_CarSelect.xaml
```

The original is `UI\Scenes\Anthem\A_CarSelect.xaml` inside the game's `media\UI.zip`. The extra styles and lists are in
`xaml/parts/`.

## Known limitations

- Only the screens that use `A_CarSelect.xaml` are covered. Others (for example the garage's car pickers elsewhere
  in the game) are left alone.
- Without brands (not sorted by manufacturer) there is no menu, by design.
- The brand row loads a few brands ahead and creates empty tiles for their other cars, so the first opening of a big
  list may take a moment.
- Logos with a light colour (made for dark backgrounds) are meant to be seen on the dark tile; a mod that changes the
  brand logos may look different.

## Credits and license

- **FH2 Grid Car Menu** by qiangqiang101, whose layout engine and page replacement this edition builds on.
- **FH2 Mod Platform** by Trinculo54.
- Forza Horizon 2 and its assets belong to Microsoft and Playground Games. This is a fan-made mod and is not affiliated
  with them.

Released under the [MIT License](LICENSE).
