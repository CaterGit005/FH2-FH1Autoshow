<h1 align="center">FH2 Grid Car Menu</h1>

A **Forza Horizon 6** style car menu for **Forza Horizon 2** on PC (Azimuth). The Autoshow (Buy Car), My Cars and the
pre-race car picker show your cars as a grid of tiles instead of a single row, grouped into columns by manufacturer,
class, decade, value or championship, with a tab strip to jump between the groups.

GridCarMenu is a mod for the [FH2 Mod Platform](https://github.com/Trinculo54/fh2-mod-platform).

![Preview](image.png)

## Features

- **A grid of car tiles**: three rows that scroll sideways, each tile with the car's name, year and make, its picture, its
  championship and its class and PI. The selected car's details and stats stay in the panel on the left.
- **Grouped like Forza Horizon 6**: each group starts at the top of a new column. The groups follow the Sort you pick:

  | Sort | Groups |
  |---|---|
  | Manufacturer | One per make; the Autoshow's recommended cars first |
  | Class | D, C, B, A, S1, S2, X |
  | Year | By decade |
  | Value | Price bands: under 10K, 10K – 25K, … 1M + (in My Cars, the car's value with its upgrades) |
  | Championship | One per championship |

  Filters keep the grouping of the sort you chose. A car list that comes with no sort (some race car pickers) is sorted
  by manufacturer; X still picks another sort.
- **Group tabs** over the grid, in the game's own tab look, with the selected car's group highlighted. When all the
  groups fit, the strip shows every one of them.
- **LB / RB jump to the previous / next group**, which lands at the left edge of the grid, as does *Jump to
  manufacturer*.
- **Buy car / Rental cars buttons** in the race car picker get their own tile and their own first group.
- **Current car**: the car you're driving gets its own group, right after Buy car, in My Cars and the race car picker.
- The column cut off at the right edge shows there's more to scroll to, and tiles are made ahead while the menu is idle,
  so scrolling and LB / RB stay smooth.
- **Favorite cars**: in My Cars, press A on a car and choose *Add as favorite* (or *Remove from favorites*). Favorites get
  a heart on their tile, and My Cars' filter menu gets *Favorites*. They're kept in `fh2-mods\GridCarMenu.ini`.
- **Unowned** in the Autoshow's filter menu, next to *Owned*: the cars you don't have in your garage.
- **In the game's language**: the game's own text, and the mod's own (the tabs *Buy car*, *Current car*, *Recommended*,
  *Other cars*, the decades and *Under 10K*, the *Favorites* and *Unowned* filters, the favorite menu items and the
  settings) translated into all the game's languages, with the platform from 2.9.0 (English on an older one). See
  [Translating](#translating).

## Controls

| Controller | Keyboard ([FH2 Mouse & Keyboard](https://github.com/qiangqiang101/FH2-MouseKeyboard)) | Does |
|---|---|---|
| D-pad / left stick | Arrow keys | Move around the grid |
| LB / RB | Page Up / Page Down | Previous / next group |
| Right stick up / down, or click | V, or the middle mouse button | Switch the stats between bars and numbers |
| A, B, X, Y, View | As before | Select, back, sort, filter, jump to manufacturer |

The game's own D-pad up / down stats toggle is moved to the right stick, since the grid needs the D-pad to move between
rows. The help bar shows the new button (with FH2 Mouse & Keyboard, its key).

## Installing

You need Azimuth. Extract the release zip into your Azimuth folder (the one with `azimuth.exe`), so you end up with:

```
DWrite.dll                 the FH2 Mod Platform
fh2-mods\GridCarMenu.dll   this mod
```

The zip ships the platform as `DWrite.dll` only, since Azimuth 1.0.3 no longer loads `d3dcompiler_47.dll`. If you have a `d3dcompiler_47.dll` from an older mod, it can stay; it's simply not used. If another mod has already installed a newer FH2 Mod Platform, keep the newer `DWrite.dll`.

To remove it, delete `fh2-mods\GridCarMenu.dll` (and `fh2-mods\GridCarMenu.ini`).

## Settings

In the game: **Pause > MODS > YOUR MODS > GridCarMenu**:

- *Grid car menu* turns the mod off and on.
- *Car pictures* shows each car on its tile from the *Front* (the game's carousel picture) or from the *Side* (the
  picture the game's car menu showed large).

Both take effect the next time the game starts. They're kept in `fh2-mods\GridCarMenu.ini` (`Enabled=0` / `1`,
`Picture=0` front / `1` side).

## Compatibility

- The mod replaces the game's car menu page, `UI\Scenes\Anthem\A_CarSelect.xaml`. Another mod that replaces the same
  page can't be used with it; `fh2-mods\platform.log` says which one got it.
- It changes a few places in the game's code (through the FH2 Mod Platform's hooks), all in the menu, nothing in
  driving. Like every platform mod it supports the one build of the game everyone plays, and stays off if the code
  isn't as it expects.
- Works with [FH2 Mouse & Keyboard](https://github.com/qiangqiang101/FH2-MouseKeyboard) and Extra Options' *Jump to
  manufacturer*.

## When something doesn't work

Look in `fh2-mods\platform.log` for the lines starting with `[GridCarMenu]`, and attach that log to an issue with the
screen and the Sort / Filter you were on.

## Building

You need CMake, Ninja and [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (on Windows or Linux), and the platform
submodule:

```
git clone --recursive https://github.com/qiangqiang101/FH2-GridCarMenu.git
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=fh2-mod-platform/cmake/mingw-w64-x86_64.cmake
cmake --build build --target gridcarmenu fh2mod_platform
```

This gives `build/GridCarMenu.dll` and the platform's `build/fh2-mod-platform/DWrite.dll`.
`tools/deploy.sh` builds and copies the DLL into a local `fh2-mods` folder (edit the path in it).

The CI ([.github/workflows/build.yml](.github/workflows/build.yml)) builds on every manual run (Actions > Build > Run
workflow, as an artifact) and on a published release, attaching `GridCarMenu-vX.Y.Z.zip`. The release tag has to match
`VERSION` in `CMakeLists.txt`.

### The page

`xaml/A_CarSelect.xaml`, built into the DLL, is the game's page with the grid put in. It's made by
`tools/gen_carselect.py` from the game's original (`UI\Scenes\Anthem\A_CarSelect.xaml` in `media\UI.zip`) and the parts
in `xaml/parts/`:

- `resources.xamlpart`: the tile and the grid's styles
- `frame.xamlpart`: the info column, the group tabs and the lists' place
- `lists.xamlpart`: the page's own list (kept, invisible) and the tile grid that shows its cars

```
python tools/gen_carselect.py <original A_CarSelect.xaml> xaml/A_CarSelect.xaml
```

### Translating

The mod's text is translated through the platform (`fh2-mod-platform/docs/translating.md` has the details):

- [`l10n/GridCarMenu.pot`](l10n/GridCarMenu.pot) lists every text, with its key, where it shows and how long it may be.
- [`l10n/`](l10n/) has one PO file per language (`de.po`, `pt_BR.po`, `zh_Hant.po`...), built into the DLL as
  `src/gridcarmenu_l10n.inc`. Where the game has the same words (*Buy car*, *Current car*, *Recommended*, the favorite
  menu items), the translations use the game's own.
- A translator can try a file in game without a build: put it in `fh2-mods\lang\Grid Car Menu\` (`pl.po`, say).

After changing the text in the code, or a PO file:

```sh
python fh2-mod-platform/tools/l10n/extract.py --domain GridCarMenu src     # l10n/GridCarMenu.pot
python fh2-mod-platform/tools/l10n/po2inc.py src/gridcarmenu_l10n.inc gridcarmenu_translations l10n/*.po
```

The game's fonts only have the characters its own text uses (a missing one shows as a box): FH2Neon's
`tools/vfont.py` and `tools/check_text.py` check the translations against them.

## How it works

The car page's code drives a one-row list, and the game's grid lists can't stand in for it. So the page keeps its list,
invisible, and a grid of tiles shows its cars with the selection bound to it. The mod (`src/`) keeps the two in step and
lays the grid out:

- `gridcarmenu.cpp`: finds the page's list and the grid, follows the selection the page sets (LB / RB, jumps, a new
  sort or filter) and scrolls the grid to it, handles the D-pad in the grouped layout, moves the stats toggle to the
  right stick, and gives the page its texts (the group tabs, long names cut to fit) through the platform's page texts.
- `layout.cpp`: reads the cars (make, class, year, value, championship), works out the sort from their order, and gives
  each car its place in the grid through the game's tile panel (where a tile goes, how wide the grid is, which tiles are
  made).
- `gamecore.cpp`: small wrappers over the game's UI framework.

Every game address is noted next to where it's used.

## Credits

- [FH2 Mod Platform](https://github.com/Trinculo54/fh2-mod-platform) by Trinculo54
- [MinHook](https://github.com/TsudaKageyu/minhook), built into the platform
- The look is Forza Horizon 6's

## License

[MIT](LICENSE).
