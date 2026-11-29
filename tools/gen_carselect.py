"""Builds xaml/A_CarSelect.xaml from the game's original A_CarSelect.xaml.

usage: python gen_carselect.py <original A_CarSelect.xaml> <output>

The original is UI\\Scenes\\Anthem\\A_CarSelect.xaml in the game's media\\UI.zip.
The page's visual-state block and every x:Name of the original are kept; the
page gets extra resources (xaml/parts/resources.xamlpart: the tile grid), and
its Frame's content is replaced (xaml/parts/frame.xamlpart: the info column,
the group tabs and the lists). The lists are xaml/parts/lists.xamlpart: the
page's own ItemsSelector, kept but invisible, and the tile grid that shows its
cars (GridCarMenu.dll keeps the two in step).
"""
import sys
from pathlib import Path

parts     = Path(__file__).resolve().parent.parent / "xaml" / "parts"
resources = (parts / "resources.xamlpart").read_text(encoding="utf-8")
lists     = (parts / "lists.xamlpart").read_text(encoding="utf-8")
frame     = (parts / "frame.xamlpart").read_text(encoding="utf-8")
a         = frame.index('<local:ItemsSelector x:Name="List"')
frame     = frame[:a] + lists + frame[frame.index('/>', a) + 2:]

src = Path(sys.argv[1]).read_text(encoding="utf-8-sig").replace("\r\n", "\n")

marker = "        </ResourceDictionary>\n    </Page.Resources>"
assert marker in src, "resource dictionary end not found"
out = src.replace(marker, resources + marker, 1)

start_marker = '                    <StackPanel Margin="0, 24, 0, 0">'
end_marker   = '                    </StackPanel>\n                </Grid>\n            </Grid>\n        </Border>'
start = out.index(start_marker)
end   = out.index(end_marker, start) + len('                    </StackPanel>\n')
out   = out[:start] + frame + out[end:]

# The stats toggle is on the right stick (the mod patches the page's bindings; its click toggles too): the help bar shows
# the click (R3), which FH2 Mouse & Keyboard shows as its key for it.
out = out.replace("local:ControllerButtonPanel.DPadVerticalDescription=", "local:ControllerButtonPanel.R3Description=")
Path(sys.argv[2]).write_text(out, encoding="utf-8", newline="\n")
print("wrote", sys.argv[2], len(out), "chars")
