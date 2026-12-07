// Grouped layout for the car grid: the cars of one group (a manufacturer, a class, a decade, a championship) fill
// columns top to bottom, and the next group starts at the top of a new column, the way Forza Horizon 6 lays out
// its car menus. The game's VirtualizingTilePanel places item i at slot i (row i % rows, column i / rows); this
// gives it a slot per item with the padding between groups, by hooking the three places it turns an index into
// a position. See layout.cpp for the addresses.
#pragma once

#include "fh2mod.h"

#include <string>

namespace gcm {

// Hooks the panel's code; enable them with the rest of the mod's hooks. Returns false (and logs) if any is refused.
bool layout_install(const FH2ModApi* api, FH2Mod* mod, char* base, void (*log)(const char*, ...));

// The grid whose panel gets the grouped layout (our "GridList"), or null to stop.
void layout_set_grid(void* grid);

// The grid's items changed (a new sort or filter): the groups are worked out again at its next layout.
void layout_invalidate();

// Works the groups out now if they are stale, without waiting for the panel to ask (UI thread). The first tiles of a page ask for
// their texts before the panel does; with no layout they would get the texts of "no brands" and keep them.
void layout_ensure_built();

// The tiles that are made from now on already have their texts (the layout was built before them): the tiles of the page's
// first range needn't be made again.
void layout_tiles_ok();

// For keyboard navigation: the item at `index` moved by one column (dcol = -1/+1) or one row (drow), in the
// grouped layout. Returns the new item index, or -1 if there's none there.
int layout_neighbour(int index, int dcol, int drow);

// Whether the grouped layout is in use now (a sort with groups), so navigation needs layout_neighbour.
bool layout_active();

// The groups, for the tab strip: how many, which one an item is in (-1 if none), and a group's name.
int layout_group_count();
int layout_group_of(int index);
std::wstring layout_group_name(int group);

// Tiles are made ahead one per frame: `poke` is called (UI thread) when another pass is wanted, and the mod
// then calls layout_tick on the UI thread's next frame.
void layout_set_poke(void (*poke)());
void layout_tick();

// Called (UI thread) each time the groups are worked out anew.
void layout_set_on_built(void (*fn)());

// Tiles cut by the edge of the grid are faded: whether this car's is, and a callback when the grid scrolls.
bool layout_is_cut(void* record);
void layout_set_on_scrolled(void (*fn)());

// Scrolls the grid so the column of item `index` is the first one shown (as far as the end allows). False if the
// grouped layout isn't in use or the panel isn't known yet.
bool layout_scroll_to_column_of(int index);

// Before the D-pad moves the focus to item `index`: if its tile isn't made (off screen), scrolls just far enough
// to show its column, so the panel makes it and the focus can land on it. False if nothing needed doing.
bool layout_reveal(int index);

// ---- The brand menu (see layout.cpp) ----
// 0: the brand menu, 1: a brand's cars in one row (or every car, when the cars aren't sorted by manufacturer).
int layout_level();
int layout_build_serial();
long long layout_brand_gid();
bool layout_brand_mode();
// Another grid takes over at this level (the cars already read are kept).
void layout_switch(void* grid, int level);
// The brand (run id) that level 1 shows.
void layout_set_brand(long long gid);
bool layout_run_at(int index, long long* gid, bool* special);
int layout_run_first(int index);
// The car at this index is the current one (the garage opens on it, not on its brand).
bool layout_is_current(int index);
int layout_current_run_first();
int layout_run_count_at(int index);
// For the tile's texts.
// kind: 0 a brand, 1 the recommended cars, 2 the current car (the steering wheel), 3 one of the page's buttons.
bool layout_rep_info(void* rec, int* count, int* kind);
int layout_tile_rep(int index);
int layout_enter_index(int rep);
bool layout_hides(void* rec);

} // namespace gcm
