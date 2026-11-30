// Grouped layout for the car grid: the cars of one group (a manufacturer, a class, a decade, a championship) fill
// columns top to bottom, and the next group starts at the top of a new column, the way Forza Horizon 6 lays out
// its car menus. The game's VirtualizingTilePanel places item i at slot i (row i % rows, column i / rows); this
// gives it a slot per item with the padding between groups, by hooking the three places it turns an index into
// a position. See layout.cpp for the addresses.
#pragma once

#include "fh2mod.h"

#include <string>

namespace gcm {

// What a group is, for its tab's look.
enum GroupKind { kGroupCars, kGroupBuy, kGroupCurrent, kGroupRecommended };

// Hooks the panel's code; enable them with the rest of the mod's hooks. Returns false (and logs) if any is refused.
bool layout_install(const FH2ModApi* api, FH2Mod* mod, char* base, void (*log)(const char*, ...));

// The grid whose panel gets the grouped layout (our "GridList"), or null to stop.
void layout_set_grid(void* grid);

// The grid's items changed (a new sort or filter): the groups are worked out again at its next layout.
void layout_invalidate();

// For keyboard navigation: the item at `index` moved by one column (dcol = -1/+1) or one row (drow), in the
// grouped layout. Returns the new item index, or -1 if there's none there.
int layout_neighbour(int index, int dcol, int drow);

// Whether the grouped layout is in use now (a sort with groups), so navigation needs layout_neighbour.
bool layout_active();

// The groups, for the tab strip: how many, which one an item is in (-1 if none), and a group's name.
int layout_group_count();
int layout_group_of(int index);
std::wstring layout_group_name(int group);
int layout_group_kind(int group);   // GroupKind

// Tiles are made ahead one per frame: `poke` is called (UI thread) when another pass is wanted, and the mod
// then calls layout_tick on the UI thread's next frame.
void layout_set_poke(void (*poke)());
// The selected car: its column is the first made after a jump.
void layout_set_focus(int index);
void layout_tick();

// Called (UI thread) each time the groups are worked out anew.
void layout_set_on_built(void (*fn)());

// Tiles cut by the edge of the grid are faded: whether this car's is, and a callback when the grid scrolls.
bool layout_is_cut(void* record);
// When the cars come in no sort order (a race's car picker lists them as they were bought): `fn` asks the page to sort
// them, so they can be grouped. Called from build_layout.
void layout_set_on_unsorted(void (*fn)());
void layout_set_on_scrolled(void (*fn)());

// Scrolls the grid so the column of item `index` is the first one shown (as far as the end allows). False if the
// grouped layout isn't in use or the panel isn't known yet.
bool layout_scroll_to_column_of(int index);

// Before the D-pad moves the focus to item `index`: if its tile isn't made (off screen), scrolls just far enough
// to show its column, so the panel makes it and the focus can land on it. False if nothing needed doing.
bool layout_reveal(int index);

} // namespace gcm
