"""Builds xaml/A_CarSelect.xaml from the game's original A_CarSelect.xaml.

usage: python gen_carselect.py <original A_CarSelect.xaml> <output>

The original is UI\\Scenes\\Anthem\\A_CarSelect.xaml in the game's media\\UI.zip.
The page is kept as it is (the car in big, its stats, the help bar) and gets:
  - extra resources (xaml/parts/resources.xamlpart: the tile styles of the brand menu and of the car row);
  - xaml/parts/host.xamlpart before the centre content: the page's own list, kept but invisible (it keeps the
    selection), and the brand menu grid; the centre content is shown only at level 1 (the car row);
  - xaml/parts/row.xamlpart in place of the carousel: the row of the brand's cars.
GridCarMenu.dll keeps the lists in step and puts one level or the other on screen (the page text GridCarMenu_Level1).
"""
import re
import sys
from pathlib import Path

parts     = Path(__file__).resolve().parent.parent / "xaml" / "parts"
resources = (parts / "resources.xamlpart").read_text(encoding="utf-8")
host      = (parts / "host.xamlpart").read_text(encoding="utf-8")
row       = (parts / "row.xamlpart").read_text(encoding="utf-8")

src = Path(sys.argv[1]).read_text(encoding="utf-8-sig").replace("\r\n", "\n")

marker = "        </ResourceDictionary>\n    </Page.Resources>"
assert marker in src, "resource dictionary end not found"
out = src.replace(marker, resources + marker, 1)

# The carousel (the game's list and the Grid around it) becomes the car row; the centre content is wrapped to show only at level 1.
centre = '                        <Grid x:Name="CentreContent"'
assert out.count(centre) == 1, "centre content not found"
carousel = re.search(r'\n\n( *)<Grid KeyboardNavigation\.DirectionalNavigation="Contained">\n *<local:ItemsSelector x:Name="List".*?/>\n *</Grid>', out, re.S)
assert carousel, "carousel not found"
out = out[:carousel.start()] + "\n                        </Grid>\n\n" + row + out[carousel.end():]
out = out.replace(centre, host + centre, 1)

# The stats toggle is on the right stick (the mod patches the page's bindings; its click toggles too): the help bar shows
# the click (R3), which FH2 Mouse & Keyboard shows as its key for it.
out = out.replace("local:ControllerButtonPanel.DPadVerticalDescription=", "local:ControllerButtonPanel.R3Description=")
Path(sys.argv[2]).write_text(out, encoding="utf-8", newline="\n")
print("wrote", sys.argv[2], len(out), "chars")
