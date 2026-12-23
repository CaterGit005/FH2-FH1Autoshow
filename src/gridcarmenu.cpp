// GridCarMenu (brand menu edition): the Autoshow ("Buy Car"), My Cars and the race car picker first show a menu of
// the brands (one tile each, with its logo); a brand opens the game's own car page, with a row of that brand's
// cars. B goes back to the brands. When the cars aren't sorted by manufacturer there are no brands, and the page
// shows all the cars in the row, as the game does.
//
// The game's page UI\Scenes\Anthem\A_CarSelect.xaml is used by all those screens. This mod swaps it for
// a copy (built into the DLL) that keeps the page as it is and puts two tile grids over its list: "BrandGrid"
// (the brand menu) and "CarRow" (the cars of one brand). The page's own list stays, invisible, and keeps the
// selection that both grids follow.
#include "fh2mod.h"
#include "gamecore.hpp"
#include "layout.hpp"
#include "texts.hpp"

#include <windows.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>


namespace {

const FH2ModApi* g_api = nullptr;
FH2Mod* g_mod          = nullptr;
std::wstring g_ini;

const char* const kPagePath = "UI/Scenes/Anthem/A_CarSelect.xaml";

void logf(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    g_api->log(g_mod, line);
}

bool read_enabled() {
    return GetPrivateProfileIntW(L"FH1Autoshow", L"Enabled", 1, g_ini.c_str()) != 0;
}

void write_enabled(bool on) {
    WritePrivateProfileStringW(L"FH1Autoshow", L"Enabled", on ? L"1" : L"0", g_ini.c_str());
}

bool load_page(const void** data, size_t* size) {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&load_page), &self))
        return false;
    HRSRC res = FindResourceW(self, L"CARSELECT_XAML", reinterpret_cast<LPCWSTR>(RT_RCDATA));
    if (!res) return false;
    HGLOBAL mem = LoadResource(self, res);
    if (!mem) return false;
    *data = LockResource(mem);
    *size = SizeofResource(self, res);
    return *data && *size;
}

void install_page() {
    const void* data = nullptr;
    size_t size      = 0;
    if (!load_page(&data, &size)) {
        logf("the page is missing from the DLL; leaving the game's car menu alone");
        return;
    }
    if (g_api->set_file(g_mod, kPagePath, data, size))
        logf("replaced %s (%zu bytes)", kPagePath, size);
    else
        logf("could not replace %s (another mod owns it, or the write failed; see above)", kPagePath);
}

// ---- What this mod changes in the game's code -------------------------------------------------------------------
// Addresses are offsets into forza_durango_release_final.exe (the 24 Nov 2015 build Azimuth runs), found by reading
// its code and by tracing the running game; the platform checks the bytes against the exe before changing anything.
//
// The car page (A_CarSelect.xaml, class ForzaUI.Scenes.Anthem.CarSelect) still drives a hidden ItemsSelector named
// "List" (page+0xA08): it fills it, sorts and filters it, moves its selection on LB/RB and "jump to manufacturer",
// and reads the selected car from it. The player sees and steers our CommonListBox "GridList", whose SelectedIndex
// is bound two-way to the List's. What the page does by itself has to reach the grid too:
//
//   game+0xCAAFE0  CarSelect::Setup(page)                       hooked: remember the page, List and GridList
//   game+0x1418F40 ItemsSelector::OnSelectionChanged(this)      hooked: the page moved the selection (LB/RB, jump)
//   game+0x166C930 ItemsControl items changed(this, a, b)       hooked: a new filter or sort refilled the grid
//   game+0x140B890 CommonListBox::Update(updatable at +0x280)   hooked: on the UI thread, scroll the grid to the
//                                                                selected car and focus its tile
//   game+0x15E0F10 DependencyObject::GetValue(obj, &out, dp, 0, 0)   *out: boxed value (an int at +0x28)
//   game+0x36D1DD8 / 0x36CF118  Selector SelectedIndex / SelectedItem properties (globals)
//   game+0x14232F0 ItemsControl::ScrollIntoView(this, item)
//   game+0x0B5AB70 UIUpdatable::Register(updatable)             a CommonListBox's is at +0x280, flag at +0x2CC,
//                                                                index to focus on its next Update at +0x2C8
//   game+0x1624C20 FindName(scope, &name, &out)  with the game's string (0x1663220 builds, 0x16650A0 frees)
//
// The page binds its stats view toggle (bars / numbers) to the D-pad's up and down (UI commands 0x52 and 0x4C,
// registered at game+0xCAB2E1 and 0xCAB303). The grid needs those to move between rows, so the two bindings are
// patched to the right stick's up and down (0x42 and 0x3E). The game then toggles on the right stick by itself.
char* g_base_ = nullptr;
using PageFn  = void* (*)(void* page);
PageFn g_setup_orig = nullptr;
void* g_list = nullptr; // the page's hidden ItemsSelector
void* g_grid = nullptr; // the grid on screen now: "BrandGrid" (level 0) or "CarRow" (level 1)
void* g_brand_grid = nullptr;   // our CommonListBox "BrandGrid": the brand menu
void* g_row_grid   = nullptr;   // our CommonListBox "CarRow": the cars of one brand, in a row
void* volatile g_page_obj = nullptr; // the car page
int g_sel_count = 0;            // the cars of the selected brand (the page text GridCarMenu_SelCount); 0: none shown
int g_applied_level = 0;        // the level the page shows now (the page text GridCarMenu_Level1)
int g_cmd_select = 18;          // FH1Autoshow.ini: the command id of A (enter a brand): 0x12 (platform.log of the car page); 0 turns it off
int g_cmd_back   = 45;          // ... of B (back to the brands): 0x2D (the id B has on the game's popups); 0 turns it off
int g_log_cmds   = 1;           // FH1Autoshow.ini LogCommands: write the command ids pressed to platform.log
volatile LONG g_force_idx    = -1;   // after a change of level: the car to focus in the new grid
volatile LONG g_focus_frames = 0;    // frames left to keep asking for that
int g_back_rep = -1;                 // the tile of the menu the car row was opened from
// Coming back from buying a car: the page is set up again, and has to show that brand's cars, not the menu.
ULONGLONG g_resume_tick = 0;         // when A was last pressed on a car of the Autoshow's car row
long long g_resume_gid  = 0;         // ... and the brand it was
bool g_resume_armed     = false;     // A was pressed on a car in the Autoshow ("CarSelectBuy") and the page hasn't been set up since
volatile LONG g_resume_pending = 0;  // the page has been set up again after that: go back to the brand once the layout is known
volatile LONG g_pending_nav  = 0;    // a D-pad press that came before the new grid was ready: done when it is

void request_sync();
void selcount_changed();
void apply_level(int level, int force_index);
bool brand_command(void* element, int id, bool pressed);
bool navigate_safe(int id);
void log_command(int id, void* element);
void page_class(void* page, char* out, size_t size);
// Set when the player presses a button that makes the page jump to another group (LB/RB, View for Jump to
// manufacturer, X for a new sort...), cleared by the D-pad and by the next selection change: only a selection
// change it's set for puts the selected car's group in the first column. The D-pad just scrolls the car into view.
volatile LONG g_jump_armed = 0;

void* find_name(void* page, const char* name) {
    using Ctor = void* (*)(void* self, const char* s, int len);
    using Dtor = void (*)(void* self);
    using Find = void* (*)(void* scope, void* str, void* out);
    alignas(16) unsigned char str[0x80] = {};
    void* out = nullptr;
    reinterpret_cast<Ctor>(g_base_ + 0x1663220)(str, name, -1);
    InterlockedIncrement(reinterpret_cast<volatile LONG*>(str + 0x10));
    void* found = reinterpret_cast<Find>(g_base_ + 0x1624C20)(page, str, &out);
    reinterpret_cast<Dtor>(g_base_ + 0x16650A0)(str);
    return found;
}

// The game makes the page's first tiles INSIDE CarSelect::Setup, before it returns and before the mod knows the page's grids; they
// ask for their texts (logo, star, hidden) there. So the first text asked for in a Setup finds the grids by name and works the
// layout out right then (platform.log: "the layout was built inside the page's setup"), and the tiles get their texts as made.
void* g_setup_page = nullptr;   // the page CarSelect::Setup is running for, or null
void* g_pre_page   = nullptr;   // the page whose layout was already worked out inside its Setup
void* g_pre_grid   = nullptr;

void pre_layout() {
    void* page = g_setup_page;
    if (!page || g_pre_page == page) return;
    g_pre_page = page;   // once per Setup, whatever happens
    __try {
        void* bg = find_name(page, "BrandGrid");
        void* rg = find_name(page, "CarRow");
        if (!bg || !rg) {
            logf("the page's grids aren't there yet inside its setup; the first tiles are made again later");
            return;
        }
        g_brand_grid = bg;
        g_row_grid   = rg;
        g_grid       = bg;   // (what the layout asks for when it is built: request_sync touches this grid)
        g_pre_grid   = bg;
        gcm::layout_set_grid(bg);
        gcm::layout_ensure_built();
        if (gcm::layout_brand_mode()) {
            gcm::layout_tiles_ok();
            logf("the layout was built inside the page's setup, before its first tiles");
        } else {
            logf("inside the page's setup the cars weren't there yet; the first tiles are made again later");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        logf("could not work out the layout inside the page's setup; the first tiles are made again later");
    }
}

void* setup_detour(void* page) {
    g_setup_page = page;
    g_pre_page   = nullptr;
    g_pre_grid   = nullptr;
    void* r = g_setup_orig(page);
    g_setup_page = nullptr;
    g_page_obj = page;
    __try {
        g_list       = *reinterpret_cast<void**>(static_cast<char*>(page) + 0xA08);
        g_brand_grid = find_name(page, "BrandGrid");
        g_row_grid   = find_name(page, "CarRow");
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_brand_grid = g_row_grid = nullptr; }
    if (!g_brand_grid || !g_row_grid) {
        logf("this car page has no brand menu or car row (another mod's page?); leaving it alone");
        g_brand_grid = g_row_grid = nullptr;
    }
    g_grid          = g_brand_grid;   // the brand menu first; the layout says if there are no brands
    g_applied_level = 0;
    InterlockedExchange(&g_force_idx, -1);
    InterlockedExchange(&g_focus_frames, 0);
    if (!(g_pre_grid && g_pre_grid == g_brand_grid && g_pre_page == page && gcm::layout_brand_mode()))   // else it was set and built in the Setup
        gcm::layout_set_grid(g_grid);
    // Nothing of the last visit is kept: the page is set up again each time (also when you come back from buying a car, or
    // go from the Autoshow to the garage), and it starts at the menu.
    g_back_rep = -1;
    InterlockedExchange(&g_pending_nav, 0);
    g_sel_count = 0;
    {
        char cls[64];
        page_class(page, cls, sizeof(cls));
        const bool resume = g_resume_armed && GetTickCount64() - g_resume_tick < 300000ULL && !std::strcmp(cls, "CarSelectBuy");
        InterlockedExchange(&g_resume_pending, resume ? 1 : 0);
        g_resume_armed = false;
        if (resume) logf("back from buying a car: going back to that brand's cars");
    }
    // The page may have worked its bindings out before this, while the state said "car row" (the last visit's): say it's the menu.
    g_api->page_text_changed(g_mod, "GridCarMenu_Level1", nullptr);
    selcount_changed();
    request_sync();
    return r;
}

using GetValueFn = void** (*)(void* obj, void** out, void* dp, void* r9, int zero);
using ScrollFn   = void (*)(void* ic, void* item);
using SelChgFn   = uint64_t (*)(void* self);
using ItemsChgFn = uint64_t (*)(void* self, void* a, void* b);
using UpdateFn   = uint64_t (*)(void* updatable);
SelChgFn g_selchg_orig       = nullptr;
ItemsChgFn g_itemschg_orig   = nullptr;
UpdateFn g_update_orig       = nullptr;
volatile LONG g_sync_pending = 0;

void release_obj(void* o) {
    if (o && InterlockedDecrement(reinterpret_cast<volatile LONG*>(static_cast<char*>(o) + 0x10)) == 0)
        reinterpret_cast<void (*)(void*)>(g_base_ + 0x257730)(o);
}

void* dp(uint32_t global) { return *reinterpret_cast<void**>(g_base_ + global); }

int get_selected_index(void* list) {
    void* out = nullptr;
    void** r  = reinterpret_cast<GetValueFn>(g_base_ + 0x15E0F10)(list, &out, dp(0x36D1DD8), nullptr, 0);
    const int idx = (r && *r) ? *reinterpret_cast<int*>(static_cast<char*>(*r) + 0x28) : -1;
    release_obj(out);
    return idx;
}

// Called on the UI thread (from the hooks above): sync on the grid's next Update, outside the change in progress.
void request_sync() {
    char* grid = static_cast<char*>(g_grid);
    if (!grid) return;
    InterlockedExchange(&g_sync_pending, 1);
    __try {
        if (!grid[0x2CC]) {
            reinterpret_cast<void (*)(void*)>(g_base_ + 0xB5AB70)(grid + 0x280);
            grid[0x2CC] = 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// Inside the grid's Update, just before it focuses the index pending at +0x2C8.
void do_sync() {
    void* list = g_list;
    void* grid = g_grid;
    if (!list || !grid) return;
    __try {
        // The layout found out that there are (no) brands, or that a brand has no cars left: the other grid takes over.
        if (gcm::layout_level() != g_applied_level) {
            apply_level(gcm::layout_level(), -1);
            return;
        }
        // A D-pad press that came while the grid that had just come wasn't ready: now it is.
        if (g_pending_nav != 0 && gcm::layout_active()) {
            const int id = static_cast<int>(InterlockedExchange(&g_pending_nav, 0));
            if (navigate_safe(id)) return;
        }
        // The tiles made before the layout was known have their texts (logo, star, hidden) from then: say they changed.
        static int seen_serial = -1;
        if (seen_serial != gcm::layout_build_serial()) {
            seen_serial = gcm::layout_build_serial();
            for (const char* name : {"GridCarMenu_Hide", "GridCarMenu_Brand", "GridCarMenu_Rec", "GridCarMenu_Cur"})
                g_api->page_text_changed(g_mod, name, nullptr);
        }
        if (g_resume_pending != 0) {
            if (gcm::layout_brand_mode() && g_applied_level == 0) {
                InterlockedExchange(&g_resume_pending, 0);
                gcm::layout_set_brand(g_resume_gid);
                const int first = gcm::layout_current_run_first();
                if (first >= 0) {
                    const int sel = get_selected_index(list);
                    long long gid = 0;
                    bool special  = false;
                    const int show = sel >= 0 && gcm::layout_run_at(sel, &gid, &special) && gid == g_resume_gid ? sel : first;
                    g_back_rep = gcm::layout_tile_rep(show);
                    apply_level(1, show);
                    return;
                }
            } else if (gcm::layout_level() == 1 && !gcm::layout_brand_mode()) {
                InterlockedExchange(&g_resume_pending, 0);   // no brands in this list: nothing to go back to
            }
        }
        int idx = get_selected_index(list);
        if (idx < 0) return;
        {   // the menu says how many cars the selected brand has
            const int n = g_applied_level == 0 ? gcm::layout_run_count_at(idx) : 0;
            if (n != g_sel_count) {
                g_sel_count = n;
                selcount_changed();
            }
        }
        if (g_focus_frames > 0 && g_force_idx >= 0) idx = g_force_idx;                         // just changed level
        else if (g_applied_level == 0 && gcm::layout_brand_mode()) idx = gcm::layout_tile_rep(idx);   // the menu has a tile for the first car of each brand, and for the current car
        // The page moved the selection itself, or the level changed: the car's column goes to the left edge.
        const bool jump = InterlockedExchange(&g_jump_armed, 0) != 0;
        if (!jump || !gcm::layout_scroll_to_column_of(idx)) {
            void* item = nullptr;
            reinterpret_cast<GetValueFn>(g_base_ + 0x15E0F10)(list, &item, dp(0x36CF118), nullptr, 0);
            if (item) {
                reinterpret_cast<ScrollFn>(g_base_ + 0x14232F0)(grid, item);
                release_obj(item);
            }
        }
        *reinterpret_cast<int*>(static_cast<char*>(grid) + 0x2C8) = idx;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        logf("sync failed; the grid stops following the page until it opens again");
        g_grid = nullptr;
    }
}

volatile LONG g_tick_pending = 0;
void poke_tick() {
    char* grid = static_cast<char*>(g_grid);
    if (!grid) return;
    InterlockedExchange(&g_tick_pending, 1);
    __try {
        if (!grid[0x2CC]) {
            reinterpret_cast<void (*)(void*)>(g_base_ + 0xB5AB70)(grid + 0x280);
            grid[0x2CC] = 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

uint64_t update_detour(void* updatable) {
    void* grid      = g_grid;
    const bool ours = grid && updatable == static_cast<char*>(grid) + 0x280;
    if (ours && InterlockedExchange(&g_tick_pending, 0)) gcm::layout_tick();
    if (ours && InterlockedExchange(&g_sync_pending, 0)) do_sync();
    // After a change of level the new grid may not have its tile made yet: ask for the focus again for a while.
    const bool focusing = ours && g_focus_frames > 0 && g_force_idx >= 0;
    if (focusing) {
        InterlockedDecrement(&g_focus_frames);
        *reinterpret_cast<int*>(static_cast<char*>(grid) + 0x2C8) = static_cast<int>(g_force_idx);
    }
    const uint64_t r = g_update_orig(updatable);
    if (focusing && g_focus_frames > 0) poke_tick();   // the update unregisters the grid: again next frame
    return r;
}

uint64_t selchg_detour(void* self) {
    const uint64_t r = g_selchg_orig(self);
    if (self && self == g_list) request_sync();
    return r;
}

uint64_t itemschg_detour(void* self, void* a, void* b) {
    // The game makes the grid's first tiles inside this call, and their texts (logo, star, hidden) come from the layout: it has
    // to be stale (so the first text asked for works it out again) before they are made, not after.
    if (self && self == g_grid) gcm::layout_invalidate();
    const uint64_t r = g_itemschg_orig(self, a, b);
    if (self && self == g_grid) {
        gcm::layout_invalidate();
        request_sync();
    }
    return r;
}

// ---- Navigation in the grouped layout ----------------------------------------------------------------------
// game+0x140B930 UIElement::DispatchCommand(element, command id, pressed) -> handled. The page gets each D-pad (or
// left stick) press as two commands: its own (0x52 up, 0x4C down, 0x4E left, 0x50 right) and a navigation one
// (0x18 up, 0x1A down, 0x17 left, 0x19 right) that, unhandled, moves the grid's focus by index: +-1 for up/down,
// +-rows for left/right. In the grouped layout that's wrong (groups are padded to whole columns), so while it's
// in use the navigation commands are handled here: the tile next to the selected one in the layout gets the
// focus (game+0x140CA40 CommonListBox::FocusItemAtIndex; the selection follows the focus), or nothing happens
// at an edge, as in the game's other grids.
using DispatchFn = bool (*)(void* element, int id, bool pressed);
using FocusFn    = void (*)(void* list, int index);
DispatchFn g_dispatch_orig = nullptr;

bool navigate(int id) {
    int dcol = 0, drow = 0;
    switch (id) {
        case 0x17: dcol = -1; break;
        case 0x19: dcol = 1; break;
        case 0x18: drow = -1; break;
        case 0x1A: drow = 1; break;
        default: return false;
    }
    void* list = g_list;
    void* grid = g_grid;
    if (!list || !grid) return false;
    if (!gcm::layout_active()) {
        // The layout of the grid that has just come isn't ready: the game's own move would do nothing, so keep the press.
        if (g_focus_frames > 0) {
            InterlockedExchange(&g_pending_nav, id);
            return true;
        }
        return false;
    }
    int cur = get_selected_index(list);
    if (g_focus_frames > 0 && g_force_idx >= 0) cur = static_cast<int>(g_force_idx);   // the focus asked for is where the player is
    if (cur < 0) return false;
    // A move by the player wins over the focus asked for when the level changed (else the first move would be undone).
    InterlockedExchange(&g_focus_frames, 0);
    InterlockedExchange(&g_force_idx, -1);
    const int target = gcm::layout_neighbour(cur, dcol, drow);
    if (target >= 0 && target != cur) {
        gcm::layout_reveal(target);   // a tile that isn't made yet can't take the focus
        reinterpret_cast<FocusFn>(g_base_ + 0x140CA40)(grid, target);
    }
    return true;
}

bool navigate_safe(int id) {
    __try {
        return navigate(id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool dispatch_detour(void* element, int id, bool pressed) {
    if (element) {
        if (pressed) log_command(id, element);
        // Only the car page's own commands: a popup over it (the car's colours, a menu) gets A and B too, and they are its.
        if (element == g_page_obj && brand_command(element, id, pressed)) return true;
    }
    // The right stick's click (command 0x77) toggles the stats too, as its up and down do (the patched bindings, 0x42 /
    // 0x3E): a keyboard has no stick to push, and FH2 Mouse & Keyboard's right stick click key (V, or the middle mouse
    // button) presses this.
    if (element && element == g_page_obj && id == 0x77) return g_dispatch_orig(element, 0x42, pressed);
    if (element && element == g_page_obj && pressed) {
        // Not the D-pad / left stick (navigation 0x17..0x1A, the page's own 0x4C..0x52) and not A/B/X/Y/the stick toggle:
        // LB 0x13, RB 0x14, View (Jump to manufacturer) and the like.
        const bool nav = (id >= 0x17 && id <= 0x1A) || id == 0x4C || id == 0x4E || id == 0x50 || id == 0x52 || id == 0x3E || id == 0x42 ||
                         id == 0x77;
        InterlockedExchange(&g_jump_armed, nav ? 0 : 1);
    }
    if (element && element == g_page_obj && id >= 0x17 && id <= 0x1A) {
        if (!pressed && gcm::layout_active()) return true;   // its release: the press was handled here
        if (pressed && navigate_safe(id)) return true;
    }
    return g_dispatch_orig(element, id, pressed);
}

DWORD WINAPI hook_thread(LPVOID) {
    char* base = static_cast<char*>(g_api->wait_for_code(0xFFFFFFFFu));
    if (!base) return 0;
    g_base_ = base;
    gcm::g_base = base;

    FH2Hook* setup = g_api->hook_function(g_mod, "CarSelect::Setup", base + 0xCAAFE0, reinterpret_cast<void*>(&setup_detour),
                                          reinterpret_cast<void**>(&g_setup_orig));
    FH2Hook* sel   = g_api->hook_function(g_mod, "ItemsSelector::OnSelectionChanged", base + 0x1418F40,
                                          reinterpret_cast<void*>(&selchg_detour), reinterpret_cast<void**>(&g_selchg_orig));
    FH2Hook* items = g_api->hook_function(g_mod, "ItemsControl::ItemsChanged", base + 0x166C930,
                                          reinterpret_cast<void*>(&itemschg_detour), reinterpret_cast<void**>(&g_itemschg_orig));
    FH2Hook* upd   = g_api->hook_function(g_mod, "CommonListBox::Update", base + 0x140B890,
                                          reinterpret_cast<void*>(&update_detour), reinterpret_cast<void**>(&g_update_orig));
    const bool hooked = setup && sel && items && upd;
    gcm::layout_install(g_api, g_mod, base, &logf);
    gcm::layout_set_poke(&poke_tick);
    gcm::layout_set_on_built(&request_sync);   // once the layout knows if there are brands, the right grid is put on screen
    g_api->hook_function(g_mod, "UIElement::DispatchCommand", base + 0x140B930, reinterpret_cast<void*>(&dispatch_detour),
                         reinterpret_cast<void**>(&g_dispatch_orig));
    if (!hooked) logf("could not hook the car page; the grid won't follow LB/RB, filters or sorting");

    // mov edx, 0x52 / 0x4C  ->  mov edx, 0x42 / 0x3E
    static const unsigned char up_old[] = {0xBA, 0x52, 0, 0, 0}, up_new[] = {0xBA, 0x42, 0, 0, 0};
    static const unsigned char dn_old[] = {0xBA, 0x4C, 0, 0, 0}, dn_new[] = {0xBA, 0x3E, 0, 0, 0};
    FH2Hook* p1 = g_api->patch_bytes(g_mod, "CarSelect: stats toggle on right stick up", base + 0xCAB2E1, up_old, up_new, 5);
    FH2Hook* p2 = g_api->patch_bytes(g_mod, "CarSelect: stats toggle on right stick down", base + 0xCAB303, dn_old, dn_new, 5);
    if (!(p1 && p2)) logf("could not move the stats toggle to the right stick; D-pad up/down toggles it as before");

    if (hooked) g_api->enable_hooks(g_mod, setup), g_api->enable_hooks(g_mod, sel), g_api->enable_hooks(g_mod, items),
        g_api->enable_hooks(g_mod, upd);
    if (p1 && p2) g_api->enable_hooks(g_mod, p1), g_api->enable_hooks(g_mod, p2);
    if (hooked) g_api->enable_hooks(g_mod, nullptr);   // the layout's hooks
    return 0;
}

// ---- Long names ---------------------------------------------------------------------------------------------
// The game's TextTrimming goes wrong on a name much longer than its tile: it draws it smaller first and then
// cuts it short, leaving a gap. So a long name is cut here, at the width the tile's title has (an estimate from
// Anthem_B at 28 px, capitals: about 22 average letters), and given to the tile with "..." (page text, API 11);
// every other car gets "" and the tile shows its own binding.
double letter_width(wchar_t c) {
    switch (c) {
        case L' ': case L'.': case L',': case L'\'': case L'I': case L'1': case L'J': case L'(': case L')': case L'-': return 0.55;
        case L'M': case L'W': return 1.35;
        default: return 1.0;
    }
}
constexpr double kTitleWidth = 23.0;   // a name this wide or less fits as it is
constexpr double kCutWidth   = 21.0;   // what's kept of a longer one, before "..."

void long_name_body(void* rec, char* out, size_t size) {
    out[0] = 0;
    if (gcm::class_name(rec) != "CarRecord") return;
    void* b          = gcm::get_property(rec, "DisplayName");
    std::wstring nm  = gcm::boxed_string(b);
    gcm::release(b);
    if (nm.empty()) return;
    CharUpperBuffW(nm.data(), static_cast<DWORD>(nm.size()));
    double w = 0;
    for (wchar_t c : nm) w += letter_width(c);
    if (w <= kTitleWidth) return;
    std::wstring cut;
    double used = 0;
    for (wchar_t c : nm) {
        if (used + letter_width(c) > kCutWidth) break;
        cut += c;
        used += letter_width(c);
    }
    while (!cut.empty() && cut.back() == L' ') cut.pop_back();
    cut += L"...";
    WideCharToMultiByte(CP_UTF8, 0, cut.c_str(), -1, out, static_cast<int>(size), nullptr, nullptr);
}
void long_name(void*, void* rec, char* out, size_t size) {
    __try {
        long_name_body(rec, out, size);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
    }
}

// ---- The brand menu -------------------------------------------------------------------------------------------
// The label under the menu, "12 AVAILABLE", for the brand that is selected. The game has no text for it. It is the mod's
// own text (texts.cpp, l10n/*.po), in the game's language as the platform knows it (it follows the game's own, not the one of
// Windows). The table below is only used when FH1Autoshow.ini says Language=es (a two-letter code): that forces a language.
struct LangText {
    const char* code;
    const char* many;   // "%d" is the number of cars
    const char* one;    // for 1 car, or null
};
const LangText kLangTexts[] = {
    {"en", "%d AVAILABLE", nullptr},
    {"es", "%d DISPONIBLES", "%d DISPONIBLE"},
    {"fr", "%d DISPONIBLES", "%d DISPONIBLE"},
    {"de", "%d VERFÜGBAR", nullptr},
    {"it", "%d DISPONIBILI", "%d DISPONIBILE"},
    {"pt", "%d DISPONÍVEIS", "%d DISPONÍVEL"},
    {"nl", "%d BESCHIKBAAR", nullptr},
    {"sv", "%d TILLGÄNGLIGA", "%d TILLGÄNGLIG"},
    {"da", "%d TILGÆNGELIGE", "%d TILGÆNGELIG"},
    {"nb", "%d TILGJENGELIGE", "%d TILGJENGELIG"},
    {"fi", "SAATAVILLA: %d", nullptr},
    {"pl", "DOSTĘPNE: %d", nullptr},
    {"cs", "DOSTUPNÉ: %d", nullptr},
    {"hu", "ELÉRHETŐ: %d", nullptr},
    {"tr", "MEVCUT: %d", nullptr},
    {"ru", "ДОСТУПНО: %d", nullptr},
    {"ja", "利用可能: %d", nullptr},
    {"ko", "이용 가능: %d", nullptr},
    {"zh", "可用: %d", nullptr},
};
char g_lang[8] = "";   // the two-letter code in use

// Only the INI's Language (a forced language): empty means "the game's own", which is not read here.
void pick_language() {
    wchar_t buf[96] = {};
    GetPrivateProfileStringW(L"FH1Autoshow", L"Language", L"", buf, 90, g_ini.c_str());
    int n = 0;
    while (n < 2 && ((buf[n] >= L'A' && buf[n] <= L'Z') || (buf[n] >= L'a' && buf[n] <= L'z'))) {   // "auto" is not a code
        g_lang[n] = static_cast<char>(buf[n] | 0x20);   // lower case
        ++n;
    }
    g_lang[n] = 0;
    if (n == 2 && buf[2] >= L'a' && buf[2] <= L'z') g_lang[0] = 0;   // three letters or more ("auto"): not a code
    if (!std::strcmp(g_lang, "no") || !std::strcmp(g_lang, "nn")) std::snprintf(g_lang, sizeof(g_lang), "nb");
}

void format_available(int count, char* out, size_t size) {
    if (!g_lang[0]) {   // the game's language, from the platform, each time (it can still be changing while the game starts)
        const std::string t = gcm::available_text(count);
        std::snprintf(out, size, "%s", t.c_str());
        return;
    }
    const LangText* use = &kLangTexts[0];
    for (const LangText& t : kLangTexts)
        if (!std::strcmp(t.code, g_lang)) use = &t;
    std::snprintf(out, size, count == 1 && use->one ? use->one : use->many, count);
}

// The page texts of the tiles (see the XAML): GridCarMenu_Hide ("1" on the cars that have no tile in the menu),
// GridCarMenu_Count ("12 CARS" on the first car of a brand), GridCarMenu_Rec ("1" on the recommended run's), and
// GridCarMenu_Level1 ("1" while the car row is on screen, "" for the menu).
void text_hide(void*, void* rec, char* out, size_t size) {
    pre_layout();
    gcm::layout_ensure_built();   // the first tiles the game makes ask before the layout panel does
    std::snprintf(out, size, "%s", rec && gcm::layout_hides(rec) ? "1" : "");
}

// kind of the tile that has this record (see layout.hpp): "1" if it is that kind, "" if not.
void kind_text(void* rec, int want, char* out, size_t size) {
    pre_layout();
    gcm::layout_ensure_built();   // see text_hide
    int n = 0, kind = -1;
    const bool rep = rec && gcm::layout_rep_info(rec, &n, &kind);
    // For the log: the first texts asked for after each layout (is the tile a rep, of what kind, when the page asks)
    static int logged_serial = -1, logged = 0;
    if (logged_serial != gcm::layout_build_serial()) logged_serial = gcm::layout_build_serial(), logged = 0;
    if (g_log_cmds && want == 0 && logged < 14) {
        ++logged;
        logf("tile text for %p: %s, kind %d, cars %d (layout %d, brands %d)", rec, rep ? "rep" : "not a rep", kind, n, gcm::layout_build_serial(),
             gcm::layout_brand_mode() ? 1 : 0);
    }
    std::snprintf(out, size, "%s", rep && kind == want ? "1" : "");
}
void text_brand(void*, void* rec, char* out, size_t size) { kind_text(rec, 0, out, size); }
void text_rec(void*, void* rec, char* out, size_t size) { kind_text(rec, 1, out, size); }
void text_cur(void*, void* rec, char* out, size_t size) { kind_text(rec, 2, out, size); }

void text_selcount(void*, void*, char* out, size_t size) {
    if (g_sel_count > 0) format_available(g_sel_count, out, size);
    else out[0] = 0;
}

// The manufacturer select's header has the number in a box and the word beside it.
void text_selnum(void*, void*, char* out, size_t size) {
    if (g_sel_count > 0) std::snprintf(out, size, "%d", g_sel_count);
    else out[0] = 0;
}

void text_sellabel(void*, void*, char* out, size_t size) {
    if (g_sel_count > 0) std::snprintf(out, size, "%s", gcm::available_label(g_sel_count).c_str());
    else out[0] = 0;
}

void selcount_changed() {
    g_api->page_text_changed(g_mod, "GridCarMenu_SelCount", nullptr);
    g_api->page_text_changed(g_mod, "GridCarMenu_SelNum", nullptr);
    g_api->page_text_changed(g_mod, "GridCarMenu_SelLabel", nullptr);
}

void text_level1(void*, void*, char* out, size_t size) {
    std::snprintf(out, size, "%s", g_applied_level == 1 ? "1" : "");
}

// Another grid goes on screen: the brand menu (level 0) or the car row (level 1). The car to focus in it is
// asked for again for a few frames: the tile may not be made yet in the first one.
void apply_level(int level, int force_index) {
    void* next = level == 1 ? g_row_grid : g_brand_grid;
    if (!next) return;
    g_applied_level = level;
    g_grid          = next;
    gcm::layout_switch(next, level);
    InterlockedExchange(&g_force_idx, force_index);
    InterlockedExchange(&g_focus_frames, force_index >= 0 ? 45 : 0);
    InterlockedExchange(&g_jump_armed, 1);
    g_api->page_text_changed(g_mod, "GridCarMenu_Level1", nullptr);
    request_sync();
    poke_tick();
}

bool selected_is_special() {
    long long gid = 0;
    bool special  = false;
    int cur       = -1;
    __try { cur = g_list ? get_selected_index(g_list) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { cur = -1; }
    return cur >= 0 && gcm::layout_run_at(cur, &gid, &special) && special;
}

void enter_brand() {
    int cur = -1;
    long long gid = 0;
    bool special  = false;
    __try { cur = g_list ? get_selected_index(g_list) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { cur = -1; }
    if (cur < 0 || !gcm::layout_run_at(cur, &gid, &special) || special) return;
    gcm::layout_set_brand(gid);
    g_back_rep = cur;   // B comes back to this tile
    apply_level(1, gcm::layout_enter_index(cur));
}

void back_to_brands() {
    int first = g_back_rep;
    if (first < 0) first = gcm::layout_current_run_first();
    if (first < 0) {
        __try { first = g_list ? get_selected_index(g_list) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { first = -1; }
    }
    apply_level(0, first);
}

void page_class_body(void* page, char* out, size_t size) {
    const std::string cls = gcm::class_name(page);
    std::snprintf(out, size, "%s", cls.c_str());
}

void page_class(void* page, char* out, size_t size) {
    out[0] = 0;
    __try { page_class_body(page, out, size); } __except (EXCEPTION_EXECUTE_HANDLER) { out[0] = 0; }
}

void log_command_body(int id, void* element) {
    static int logged = 0;
    const bool nav = (id >= 0x17 && id <= 0x1A) || id == 0x4C || id == 0x4E || id == 0x50 || id == 0x52 || id == 0x3E || id == 0x42;
    if (!g_log_cmds || nav || logged >= 400) return;
    ++logged;
    const std::string cls = gcm::class_name(element);
    logf("command 0x%X (%d) pressed on %s%s (the %s)", id, id, cls.c_str(), element == g_page_obj ? " [the page]" : "",
         g_applied_level == 1 ? "car row" : "brand menu");
}

void log_command(int id, void* element) {
    __try { log_command_body(id, element); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// The commands the brand menu takes over. Until the ids of A and B are known (FH1Autoshow.ini, CmdSelect / CmdBack;
// platform.log lists the ids pressed) RB enters the selected brand and LB goes back to the brands. The game's own use
// of LB / RB (the previous / next manufacturer) is off whenever there are brands. A command taken on its press is
// taken on its release too.
bool brand_command(void* element, int id, bool pressed) {
    static int eat_release = 0;
    if (!pressed) {
        if (id == eat_release) {
            eat_release = 0;
            return true;
        }
        return false;
    }
    if (!gcm::layout_brand_mode() || !g_row_grid || !g_brand_grid) return false;
    const int level = g_applied_level;
    bool handled    = false;
    if (element == g_page_obj && g_cmd_select != 0 && id == g_cmd_select && level == 1) {
        // A on a car: the game goes to the car's purchase page. When that is left the page is set up again.
        g_resume_gid   = gcm::layout_brand_gid();
        g_resume_tick  = GetTickCount64();
        g_resume_armed = true;
    }
    if (element == g_page_obj && g_cmd_back != 0 && id == g_cmd_back && level == 0) g_resume_armed = false;   // leaving the page
    if (element == g_page_obj && (id == 0x13 || id == 0x14)) {
        // LB / RB: the game's previous / next manufacturer is off whenever there are brands. They enter / leave a brand
        // only until A and B are set up (FH1Autoshow.ini); with both set they do nothing.
        const bool ab_set = g_cmd_select != 0 && g_cmd_back != 0;
        if (!ab_set && id == 0x14 && level == 0) enter_brand();
        if (!ab_set && id == 0x13 && level == 1) back_to_brands();
        handled = true;
    } else if (g_cmd_select != 0 && id == g_cmd_select && level == 0 && !selected_is_special()) {
        enter_brand();
        handled = true;
    } else if (g_cmd_back != 0 && id == g_cmd_back && level == 1) {
        back_to_brands();
        handled = true;
    }
    if (handled) eat_release = id;
    return handled;
}

void on_toggle(void*, const char* key, int value) {
    if (std::strcmp(key, "Grid") != 0) return;
    write_enabled(value != 0);
}

} // namespace

FH2MOD_EXPORT int fh2mod_init(const FH2ModApi* api) {
    if (api->api_version < 4) return 1; // settings rows need API 4 (set_file needs 2)
    g_api = api;

    FH2ModInfo info{};
    info.size             = sizeof info;
    info.name             = "FH1Autoshow";
    info.version          = "1.0.5";
    info.github_repo      = "";   // not the original GridCarMenu's repository: its releases are not this mod's updates
    info.platform_version = FH2MOD_PLATFORM_VERSION;
    info.check_updates    = 0;
    info.description      = "Shows the brands first in the Autoshow and My Cars, then the game's own car page with that brand's cars.";
    g_mod                 = api->register_mod(&info);
    if (!g_mod) return 1;
    gcm::texts_init(api, g_mod);   // the mod's text in the game's language (platform 2.9.0 or later; English before)

    g_ini = std::wstring(api->azimuth_dir) + L"/fh2-mods/FH1Autoshow.ini";
    const bool enabled = read_enabled();

    FH2Setting s{};
    s.size          = sizeof s;
    s.key           = "Grid";
    s.label         = "FH1 Autoshow menu";
    s.description   = "Manufacturer select first in the Autoshow and My Cars.";
    s.value         = enabled ? 1 : 0;
    s.needs_restart = 1;
    s.on_change     = on_toggle;
    api->add_setting(g_mod, &s);

    if (enabled) {
        install_page();
        if (api->api_version >= 11) api->add_page_text(g_mod, "GridCarMenu_LongName", &long_name, nullptr);
        if (api->api_version >= 11) {
            api->add_page_text(g_mod, "GridCarMenu_Hide", &text_hide, nullptr);
            api->add_page_text(g_mod, "GridCarMenu_Brand", &text_brand, nullptr);
            api->add_page_text(g_mod, "GridCarMenu_Cur", &text_cur, nullptr);
            api->add_page_text(g_mod, "GridCarMenu_Rec", &text_rec, nullptr);
            api->add_page_text(g_mod, "GridCarMenu_Level1", &text_level1, nullptr);
            api->add_page_text(g_mod, "GridCarMenu_SelCount", &text_selcount, nullptr);
            api->add_page_text(g_mod, "GridCarMenu_SelNum", &text_selnum, nullptr);
            api->add_page_text(g_mod, "GridCarMenu_SelLabel", &text_sellabel, nullptr);
        }
        pick_language();
        g_cmd_select = static_cast<int>(GetPrivateProfileIntW(L"FH1Autoshow", L"CmdSelect", 18, g_ini.c_str()));
        g_cmd_back   = static_cast<int>(GetPrivateProfileIntW(L"FH1Autoshow", L"CmdBack", 45, g_ini.c_str()));
        g_log_cmds   = static_cast<int>(GetPrivateProfileIntW(L"FH1Autoshow", L"LogCommands", 1, g_ini.c_str()));
        if (api->api_version >= 7)
            if (HANDLE t = CreateThread(nullptr, 0, hook_thread, nullptr, 0, nullptr)) CloseHandle(t);
    } else {
        api->clear_file(g_mod, nullptr);
        logf("switched off in the settings; the game's own car menu is used");
    }
    return 0;
}
