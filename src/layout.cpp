#include "layout.hpp"

#include "gamecore.hpp"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <cstdarg>
#include <string>
#include <unordered_map>
#include <vector>

// The game's VirtualizingTilePanel (Orientation Vertical: items fill a column, then the next):
//   game+0x140E930  GetChildRect(panel, Rect* out, int index, Size* final)  row = index % rows, col = index / rows
//                   (also used by BringIndexIntoView, game+0x1408480)
//   game+0x1408DF0  CalculateExtent(panel, Size* out, Size* available, int itemCount)   from UpdateScrollInfo
//   game+0x14107E0  GetVisibleRange(panel, int* first, int* last)   which items to realize for the scroll offset
//   game+0x140E7C0  GetCleanupRange(panel, int* first, int* last)   which realized items CleanUpItems keeps
//   game+0x14D8CB0  ItemsOwner(panel) -> the ItemsControl it hosts items for (no reference)
//   game+0x1432BE0  ChildHeight(panel), game+0x1432C70 ChildWidth(panel)  (floats)
// Panel fields: +0x264 extent (w, h), +0x26C viewport (w, h), +0x274 offset (x, y).

namespace gcm {
namespace {

using RectFn   = float* (*)(void* panel, float* out, int index, float* final_size);
using ExtentFn = float* (*)(void* panel, float* out, float* available, int count);
using RangeFn  = void (*)(void* panel, int* first, int* last);
using OwnerFn  = void* (*)(void* panel);
using FloatFn  = float (*)(void* panel);

RectFn o_rect     = nullptr;
ExtentFn o_extent = nullptr;
RangeFn o_range   = nullptr;
RangeFn o_keep    = nullptr;
void (*g_log)(const char*, ...) = nullptr;
void (*g_on_built)() = nullptr;   // the groups were (re)worked out: the mod refreshes what shows them

void* g_grid = nullptr;
bool g_dirty = true;
int g_count  = -1;
int g_rows   = 3;
std::vector<int> g_slot;          // item index -> layout slot
std::vector<int> g_item_at_slot;  // slot -> item index, or -1 for padding
int g_total_slots = 0;
// Columns of one group sit closer than the gap between groups (as Forza Horizon 6 has it): column c is drawn
// g_tight[c] * kTightenBy px left of where the panel puts it, g_tight[c] being how many same-group column
// boundaries come before it.
constexpr float kTightenBy = 7.0f;
constexpr float kEndRoom   = 24.0f;   // after the last column   // the tiles' 16 px gap becomes 9 px inside a group
std::vector<int> g_tight;
float col_x(int col, float cw) {
    const int t = col < static_cast<int>(g_tight.size()) ? g_tight[static_cast<size_t>(col)] : (g_tight.empty() ? 0 : g_tight.back());
    return static_cast<float>(col) * cw - static_cast<float>(t) * kTightenBy;
}
// The column whose left edge is at x or before it.
int col_at(float x, float cw) {
    int lo = 0, hi = static_cast<int>(g_tight.size()) - 1;
    while (lo < hi) {
        const int mid = (lo + hi + 1) / 2;
        if (col_x(mid, cw) <= x) lo = mid; else hi = mid - 1;
    }
    return lo;
}
float g_arranged_height = 0;
bool g_active     = false;

bool is_our_panel(void* panel) {
    if (!g_grid || !panel) return false;
    __try {
        return reinterpret_cast<OwnerFn>(g_base + 0x14D8CB0)(panel) == g_grid;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- Working out the groups -------------------------------------------------------------------------------
// The page sorts the list itself (X: manufacturer, class, year, value, championship); the sort isn't told to the
// list, so it's read off the cars: the key whose values come in the fewest runs, as long as that's clearly a
// grouping. The cars the page puts first as recommended ("IsRecommended") are one group of their own.
struct Car {
    bool recommended = false;
    bool special     = false;   // the page's "buy a car" / "rental cars" button, not a car
    long long make = 0, cls = 0, year = 0, decade = 0, bucket = 0, price = 0, value = 0, band = 0;
    std::wstring make_name, bucket_name;   // for the group tabs
};

// The groups in order, for the tab strip: the first car of each and its name.
struct Group {
    int first;
    std::wstring name;
};
std::vector<Group> g_groups;
int g_sort = -1;   // the sort the cars were last found in (keys in build_layout): kept while a filter changes

// ---- The brand menu --------------------------------------------------------------------------------------
// Level 0 is the brand menu: one tile per brand (the first car of each run of one make; the page's buttons and the
// recommended cars are runs of their own), the other cars of the run share its slot and are drawn empty. Level 1
// is the car row of one brand: only that run's cars have slots (item i of the run is slot i - first), the cars
// before it are at slot -1 and the ones after it far away, so the panel never makes their tiles. When the sort
// isn't by manufacturer there are no brands: level 1 and the layout the game has, all the cars in the one row.
struct Run {
    int first, last;
    long long gid;   // make id; < 0 for the page's buttons (-1000 - i) and the recommended cars (-2)
    bool recommended;
};
constexpr int kFarSlot = 1 << 28;
int g_level               = 0;      // 0: the brand menu, 1: the car row
bool g_brand_mode         = false;  // the cars are in runs of one brand now
bool g_was_brand_mode     = false;
long long g_brand_gid     = 0;      // the run shown at level 1
std::vector<Run> g_runs;
std::unordered_map<void*, std::pair<int, bool>> g_rep_info;   // the first car's record of a run -> {cars in it, recommended run}
int g_lim_lo = 0, g_lim_hi = -1;    // the item indexes whose tiles may be made
float g_clear = 1500.0f;            // the width of the grid in which the D-pad keeps the selected tile
std::wstring upper(std::wstring w) {
    if (!w.empty()) CharUpperBuffW(w.data(), static_cast<DWORD>(w.size()));
    return w;
}

long long boxed_key(void* item, const char* prop, bool text) {
    void* b      = get_property(item, prop);
    long long v  = 0;
    if (text) {
        const std::wstring s = boxed_string(b);
        for (wchar_t c : s) v = v * 131 + c;
    } else {
        v = b ? *reinterpret_cast<long long*>(static_cast<char*>(b) + 0x28) : 0;
    }
    release(b);
    return v;
}

// The cars' keys, by record: a re-sort or a filter only reads cars not seen before. Cleared when the page opens.
std::unordered_map<void*, Car> g_cache;
std::vector<void*> g_recs;   // the records in the order the last layout was built for
int g_built_rows = 0;

// 1: read (cars filled), 0: the same records in the same order as last time (nothing to do), -1: failed.
// Price bands for the Value sort's tabs.
constexpr long long kBandTop[]           = {10000, 25000, 50000, 100000, 250000, 500000, 1000000};
const wchar_t* const kBandName[]         = {L"UNDER 10K", L"10K - 25K", L"25K - 50K", L"50K - 100K", L"100K - 250K",
                                            L"250K - 500K", L"500K - 1M", L"1M +"};
long long price_band(long long price) {
    long long b = 0;
    while (b < 7 && price >= kBandTop[b]) ++b;
    return b;
}

int read_cars(void* grid, std::vector<Car>& cars) {
    void* items = items_of(grid);
    if (!items) return -1;
    const int n = item_count(items);
    if (n < 0 || n > 5000) return -1;
    using AtFn = void** (*)(void*, void**, int);
    auto at    = reinterpret_cast<AtFn>((*reinterpret_cast<void***>(items))[9]);   // ItemCollection::GetItemAt
    std::vector<void*> recs(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        void* rec = nullptr;
        at(items, &rec, i);
        if (!rec) return -1;
        recs[static_cast<size_t>(i)] = rec;
        release(rec);   // the collection keeps it alive; only its identity is kept here
    }
    if (recs == g_recs && g_built_rows == g_rows) return 0;
    cars.assign(static_cast<size_t>(n), Car{});
    for (int i = 0; i < n; ++i) {
        void* rec = recs[static_cast<size_t>(i)];
        auto hit  = g_cache.find(rec);
        if (hit != g_cache.end()) {
            cars[static_cast<size_t>(i)] = hit->second;
            continue;
        }
        Car& c  = cars[static_cast<size_t>(i)];
        void* r = get_property(rec, "IsRecommended");
        c.recommended = r && *reinterpret_cast<unsigned char*>(static_cast<char*>(r) + 0x28);
        for (const char* f : {"IsBuyCarButton", "IsRentalCarsButton"}) {
            void* b = get_property(rec, f);
            c.special |= b && *reinterpret_cast<unsigned char*>(static_cast<char*>(b) + 0x28);
            release(b);
        }
        release(r);
        c.make   = boxed_key(rec, "MakeID", false);
        c.cls    = boxed_key(rec, "ClassID", false);
        c.year   = boxed_key(rec, "Year", false);
        c.decade = c.year / 10;
        {
            void* b = get_property(rec, "CarCreditCost");   // a boxed int
            c.price = b ? *reinterpret_cast<int*>(static_cast<char*>(b) + 0x28) : 0;
            release(b);
            // A car's value (My Cars: the price plus its upgrades, what its Value sort uses); the Autoshow's cars
            // have it too, or not, and then the price stands for it.
            void* v = get_property(rec, "CarValue");
            c.value = v ? *reinterpret_cast<int*>(static_cast<char*>(v) + 0x28) : c.price;
            release(v);
        }
        c.bucket = boxed_key(rec, "CarBucket", true);
        for (auto [prop, out] : {std::pair<const char*, std::wstring*>{"MakeName", &c.make_name}, {"CarBucket", &c.bucket_name}}) {
            void* b = get_property(rec, prop);
            *out    = upper(boxed_string(b));
            release(b);
        }
        g_cache.emplace(rec, c);
    }
    g_recs.swap(recs);
    g_built_rows = g_rows;
    return 1;
}

int read_cars_safe(void* grid, std::vector<Car>& cars) {
    __try {
        return read_cars(grid, cars);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void build_layout() {
    g_dirty = false;
    std::vector<Car> cars;
    const int got = read_cars_safe(g_grid, cars);
    if (got == 0) return;   // the same cars in the same order: the layout stands
    g_active = false;
    g_slot.clear();
    g_item_at_slot.clear();
    g_tight.clear();
    g_groups.clear();
    g_runs.clear();
    g_rep_info.clear();
    g_total_slots = 0;
    g_brand_mode  = false;
    g_lim_lo      = 0;
    g_lim_hi      = -1;
    if (got < 0) {
        g_recs.clear();
        g_was_brand_mode = false;
        g_level          = 1;
        g_clear          = 1728.0f;
        if (g_log) g_log("couldn't read the cars; the grid is laid out without brands");
        return;
    }
    const int n = static_cast<int>(cars.size());
    g_count     = n;

    // The leading recommended cars, then the rest grouped by the key with the fewest runs.
    // The page's buttons first (buy a car, rental cars: a group of their own, as Forza Horizon 6 has it), then the
    // recommended cars (another), then the rest.
    int specials = 0;
    while (specials < n && cars[static_cast<size_t>(specials)].special) ++specials;
    int head = specials;
    while (head < n && cars[static_cast<size_t>(head)].recommended) ++head;
    if (head == n) head = specials;
    long long Car::* keys[] = {&Car::make, &Car::cls, &Car::decade, &Car::bucket, &Car::band};   // groups, by sort
    const char* names[]     = {"manufacturer", "class", "decade", "championship", "value"};
    int best = -1, best_runs = 0;
    const int rest = n - head;

    // Which sort the page uses isn't told to the list, so it's read off the cars: each sort puts them in order of its
    // own key (makes A to Z, classes, years, values; either way), and a filter keeps that order. The sort found last
    // time is kept while the cars are still in its order (a filter can leave cars that happen to be in order by other
    // keys too). A key that's the same for every car is what a filter picked; if it's the sort's, the cars are one group.
    auto in_order = [&](auto&& get) {
        bool up = true, down = true, varied = false;
        for (int i = head + 1; i < n; ++i) {
            const auto a = get(cars[static_cast<size_t>(i - 1)]), b = get(cars[static_cast<size_t>(i)]);
            up &= !(b < a), down &= !(a < b), varied |= a != b;
        }
        return std::pair<bool, bool>{up || down, varied};   // in order; not all the same
    };
    const auto by_make  = in_order([](const Car& c) { return c.make_name; });
    const auto by_class = in_order([](const Car& c) { return c.cls; });
    const auto by_year  = in_order([](const Car& c) { return c.year; });
    const auto by_champ = in_order([](const Car& c) { return c.bucket_name; });
    const auto by_val   = in_order([](const Car& c) { return c.value; });
    const auto by_price = in_order([](const Car& c) { return c.price; });
    const bool value_ok = (by_val.first && by_val.second) || (by_price.first && by_price.second);
    for (Car& c : cars) c.band = price_band(by_val.first && by_val.second ? c.value : c.price);
    const std::pair<bool, bool> order[5] = {by_make, by_class, by_year, by_champ, {value_ok, value_ok}};

    auto runs_of = [&](int k) {
        int runs = 0;
        for (int i = head; i < n; ++i)
            if (i == head || cars[static_cast<size_t>(i)].*keys[k] != cars[static_cast<size_t>(i - 1)].*keys[k]) ++runs;
        return runs;
    };
    if (rest >= 1 && g_sort >= 0 && order[g_sort].first) {
        best = g_sort;   // the same sort as before, still in its order (or one group of it)
    } else {
        // A new sort: the key the cars are in order of (and that varies), with the fewest groups.
        for (int k = 0; k < 5; ++k)
            if (order[k].first && order[k].second && rest >= 4) {
                const int r = runs_of(k);
                if (best < 0 || r < best_runs) best = k, best_runs = r;
            }
        // Nothing in order: the old guess, the varying key with the fewest groups, if they're groups at all.
        if (best < 0) {
            for (int k = 0; k < 4; ++k) {
                const int r = runs_of(k);
                if (r > 1 && (best < 0 || r < best_runs)) best = k, best_runs = r;
            }
            if (best >= 0 && best_runs * 3 > rest * 2) best = -1;
        }
        if (best >= 0) g_sort = best;
    }
    if (best >= 0) best_runs = runs_of(best);
    g_lim_hi = n - 1;

    // Brands: only when the page has the cars sorted by manufacturer, so each make is a run of its own.
    bool brands = false;
    if (best == 0 && rest >= 1) {
        for (int i = 0; i < n; ++i) {
            const Car& c        = cars[static_cast<size_t>(i)];
            const long long gid = i < specials ? -1000 - i : (i < head ? -2 : c.make);
            if (i > 0 && gid == g_runs.back().gid) g_runs.back().last = i;
            else g_runs.push_back({i, i, gid, gid == -2});
        }
        brands = g_runs.size() >= 2;
    }
    if (!brands) {
        g_runs.clear();
        g_was_brand_mode = false;
        g_level          = 1;   // all the cars in one row, as the game lays them out
        g_clear          = 1728.0f;
        if (g_log) g_log("%d cars, no brands in this order: one row", n);
        return;
    }
    if (!g_was_brand_mode) g_level = 0;   // the brands have just come (a new page, or the sort is by manufacturer again)
    g_was_brand_mode = true;
    g_brand_mode     = true;
    int shown = -1;
    if (g_level == 1) {
        for (size_t r = 0; r < g_runs.size(); ++r)
            if (g_runs[r].gid == g_brand_gid) shown = static_cast<int>(r);
        if (shown < 0) g_level = 0;   // none of that brand's cars is left (a filter): back to the menu
    }
    for (const Run& run : g_runs)
        g_rep_info[g_recs[static_cast<size_t>(run.first)]] = {run.last - run.first + 1, run.recommended};

    g_slot.resize(static_cast<size_t>(n));
    if (g_level == 0) {
        for (size_t r = 0; r < g_runs.size(); ++r) {
            for (int i = g_runs[r].first; i <= g_runs[r].last; ++i) g_slot[static_cast<size_t>(i)] = static_cast<int>(r);
            g_item_at_slot.push_back(g_runs[r].first);
        }
        g_total_slots = static_cast<int>(g_runs.size());
        g_clear       = 1500.0f;
    } else {
        const Run& R = g_runs[static_cast<size_t>(shown)];
        for (int i = 0; i < n; ++i)
            g_slot[static_cast<size_t>(i)] = i < R.first ? -1 : (i > R.last ? kFarSlot : i - R.first);
        for (int i = R.first; i <= R.last; ++i) g_item_at_slot.push_back(i);
        g_total_slots = R.last - R.first + 1;
        g_lim_lo      = R.first;
        g_lim_hi      = R.last;
        g_clear       = 1728.0f;
    }
    g_tight.assign(static_cast<size_t>((g_total_slots + g_rows - 1) / g_rows), 0);
    g_active = true;
    if (g_on_built) g_on_built();
    if (g_log) g_log("%d cars in %d brands, level %d, %d columns", n, static_cast<int>(g_runs.size()), g_level,
                     (g_total_slots + g_rows - 1) / g_rows);
}

// Rows: as GetChildRect works them out, the arranged height over the child height (the panel's viewport height
// until it has been arranged).
int rows_for(void* panel, float height) {
    __try {
        const float ch = reinterpret_cast<FloatFn>(g_base + 0x1432BE0)(panel);   // ChildHeight
        if (ch > 0 && height >= ch) return std::max(1, static_cast<int>(height / ch));
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return g_rows;
}

void ensure_layout(void* panel) {
    if (!g_dirty) return;
    if (g_arranged_height <= 0) g_rows = rows_for(panel, *reinterpret_cast<float*>(static_cast<char*>(panel) + 0x270));
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    build_layout();
    QueryPerformanceCounter(&t1);
    const double ms = 1000.0 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(f.QuadPart);
    if (ms > 2.0 && g_log) g_log("working out the groups took %.0f ms", ms);
}

int slot_of(int index) {
    if (!g_active || index < 0 || index >= static_cast<int>(g_slot.size())) return index;
    return g_slot[static_cast<size_t>(index)];
}

// ---- The hooks --------------------------------------------------------------------------------------------
float g_last_off = -1.0f;
void (*g_on_scrolled)() = nullptr;
void check_scrolled(void* panel) {
    const float off = *reinterpret_cast<float*>(static_cast<char*>(panel) + 0x274);
    if (off != g_last_off) {
        g_last_off = off;
        if (g_on_scrolled) g_on_scrolled();   // which tiles are cut by the edge has changed
    }
}

float* rect_detour(void* panel, float* out, int index, float* final_size) {
    if (is_our_panel(panel)) {
        check_scrolled(panel);
        if (final_size && final_size[1] > 0 && final_size[1] != g_arranged_height) {
            g_arranged_height = final_size[1];
            const int rows   = rows_for(panel, g_arranged_height);
            if (rows != g_rows) {
                g_rows  = rows;
                g_dirty = true;
                build_layout();   // the extent catches up at the next measure
            }
        }
        if (g_active) {
            const int slot = slot_of(index);
            float* r       = o_rect(panel, out, slot, final_size);
            const int col  = slot / g_rows;
            if (r && !g_tight.empty()) r[0] = col_x(col, r[2]);   // x, from the child width the panel used (r[2])
            return r;
        }
    }
    return o_rect(panel, out, index, final_size);
}

float* extent_detour(void* panel, float* out, float* available, int count) {
    if (is_our_panel(panel)) {
        if (count != g_count) g_dirty = true;
        ensure_layout(panel);
        if (g_active && count == g_count) {
            float* r = o_extent(panel, out, available, g_total_slots);
            const int cols = (g_total_slots + g_rows - 1) / g_rows;
            if (r && cols > 0 && !g_tight.empty()) r[0] -= static_cast<float>(g_tight.back()) * kTightenBy;   // ends at the last column
            if (r) r[0] += kEndRoom;   // room for the selected last tile, which is drawn a little bigger
            (void)cols;
            return r;
        }
    }
    return o_extent(panel, out, available, count);
}

// The items whose slots the viewport shows (whole columns). False if unknown.
bool on_screen_items(void* panel, int* first, int* last) {
    if (!g_active || g_slot.empty()) return false;
    float off = 0, vw = 0, cw = 1;
    __try {
        off = *reinterpret_cast<float*>(static_cast<char*>(panel) + 0x274);
        vw  = *reinterpret_cast<float*>(static_cast<char*>(panel) + 0x26C);
        cw  = reinterpret_cast<FloatFn>(g_base + 0x1432C70)(panel);   // ChildWidth
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (cw <= 0) return false;
    const int first_slot = std::max(0, col_at(off, cw)) * g_rows;
    const int last_slot  = (col_at(off + vw - 1.0f, cw) + 1) * g_rows - 1;
    const auto lo = std::lower_bound(g_slot.begin(), g_slot.end(), first_slot);
    const auto hi = std::upper_bound(g_slot.begin(), g_slot.end(), last_slot);
    const int n   = static_cast<int>(g_slot.size());
    *first        = std::min(static_cast<int>(lo - g_slot.begin()), n - 1);
    *last         = std::max(*first, static_cast<int>(hi - g_slot.begin()) - 1);
    return true;
}

// Making a tile costs the game 10-15 ms, so the tiles a few columns either side of the screen are made ahead,
// one per frame while the menu is idle (layout_tick asks for the next pass), and kept: LB/RB to a nearby group
// then finds its tiles made. g_lo..g_hi is the range the panel has; only what's on screen is ever made at once.
constexpr int kAheadColumns = 8;
int g_lo = -1, g_hi = -1;
bool g_more = false;
void* g_panel = nullptr;
void (*g_poke)() = nullptr;   // asks for a layout_tick on the UI thread's next frame

bool realized_range(void* panel, int* first, int* last) {
    int vlo, vhi;
    if (!on_screen_items(panel, &vlo, &vhi)) return false;
    const int n     = static_cast<int>(g_slot.size());
    const int ahead = kAheadColumns * g_rows;
    int tlo = std::max(std::max(0, g_lim_lo), vlo - ahead), thi = std::min(std::min(n - 1, g_lim_hi), vhi + ahead);
    if (g_brand_mode && g_level == 0 && !g_runs.empty()) {
        // The brand menu: the look-ahead is a few brands, whatever number of cars they have (the slot is the run's number).
        const int runs = static_cast<int>(g_runs.size());
        const int ahead_brands = 5 * g_rows;
        const int slo = std::min(runs - 1, std::max(0, g_slot[static_cast<size_t>(vlo)]));
        const int shi = std::min(runs - 1, std::max(0, g_slot[static_cast<size_t>(vhi)]));
        tlo = g_runs[static_cast<size_t>(std::max(0, slo - ahead_brands))].first;
        thi = g_runs[static_cast<size_t>(std::min(runs - 1, shi + ahead_brands))].last;
    }
    int lo, hi;
    if (g_lo < 0 || g_hi < vlo - 1 || g_lo > vhi + 1) {
        lo = vlo, hi = vhi;   // a jump past what's made: only what's on screen now
    } else {
        lo = std::max(tlo, std::min(g_lo, vlo));
        hi = std::min(thi, std::max(g_hi, vhi));
    }
    // One more tile ahead, on the side that has fewer.
    if (hi < thi && (lo <= tlo || hi - vhi <= vlo - lo)) ++hi;
    else if (lo > tlo) --lo;
    g_more = lo > tlo || hi < thi;
    g_lo = lo, g_hi = hi;
    *first = lo, *last = hi;
    return true;
}


void range_detour(void* panel, int* first, int* last) {
    o_range(panel, first, last);
    if (is_our_panel(panel) && realized_range(panel, first, last)) {
        g_panel = panel;
        check_scrolled(panel);
        if (g_more && g_poke) g_poke();
    }
}

// game+0x140E7C0: the range CleanUpItems (game+0x1409A00) keeps, worked out in item indexes around the focused
// one. In the grouped layout that drops tiles still on screen, which the next measure makes again: the same
// range as the realized one instead.
void keep_detour(void* panel, int* first, int* last) {
    o_keep(panel, first, last);
    if (is_our_panel(panel) && g_active && g_lo >= 0) *first = g_lo, *last = g_hi;
}

} // namespace

bool layout_install(const FH2ModApi* api, FH2Mod* mod, char* base, void (*log)(const char*, ...)) {
    g_log = log;
    FH2Hook* a = api->hook_function(mod, "VirtualizingTilePanel::GetChildRect", base + 0x140E930, reinterpret_cast<void*>(&rect_detour),
                                    reinterpret_cast<void**>(&o_rect));
    FH2Hook* b = api->hook_function(mod, "VirtualizingTilePanel::CalculateExtent", base + 0x1408DF0,
                                    reinterpret_cast<void*>(&extent_detour), reinterpret_cast<void**>(&o_extent));
    FH2Hook* c = api->hook_function(mod, "VirtualizingTilePanel::GetVisibleRange", base + 0x14107E0,
                                    reinterpret_cast<void*>(&range_detour), reinterpret_cast<void**>(&o_range));
    FH2Hook* d = api->hook_function(mod, "VirtualizingTilePanel::GetCleanupRange", base + 0x140E7C0,
                                    reinterpret_cast<void*>(&keep_detour), reinterpret_cast<void**>(&o_keep));
    if (a && b && c && d) return true;
    if (log) log("couldn't hook the grid's panel; cars are laid out without groups");
    return false;
}

void layout_tick() {
    // game+0x15356A0 UIElement::InvalidateArrange: the panel's next arrange makes the next tile ahead.
    if (!g_more || !g_panel) return;
    g_more = false;
    __try {
        reinterpret_cast<void (*)(void*)>(g_base + 0x15356A0)(g_panel);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void layout_set_poke(void (*poke)()) { g_poke = poke; }
void layout_set_on_built(void (*fn)()) { g_on_built = fn; }


// The panel's IScrollInfo (at +0x1F0), slot 23: SetHorizontalOffset(iface, float), which clamps it to the extent.
// The width of the four whole columns the grid shows (of its 1396 px): the D-pad keeps the selected car in them, so
// the half column at the right edge is always the next one.

bool layout_reveal(int index) {
    if (!g_active || !g_panel || index < 0 || index >= static_cast<int>(g_slot.size()) || g_tight.empty()) return false;
    __try {
        const float cw  = reinterpret_cast<FloatFn>(g_base + 0x1432C70)(g_panel);   // ChildWidth
        const float off = *reinterpret_cast<float*>(static_cast<char*>(g_panel) + 0x274);
        if (cw <= 0) return false;
        if (g_slot[static_cast<size_t>(index)] < 0 || g_slot[static_cast<size_t>(index)] >= g_total_slots) return false;
        const int col = g_slot[static_cast<size_t>(index)] / g_rows;
        const float x = col_x(col, cw);
        float to      = off;
        if (x < off - 0.5f) {
            to = x;   // left: its column becomes the first one
        } else if (x + cw > off + g_clear + 0.5f) {
            // right: the first column whose start leaves this one inside the clear area
            const int cols = static_cast<int>(g_tight.size());
            int c          = 0;
            while (c < cols && col_x(c, cw) < x + cw - g_clear - 0.5f) ++c;
            to = col_x(c, cw);
        } else {
            return false;
        }
        char* iface = static_cast<char*>(g_panel) + 0x1F0;
        using SetFn = void (*)(void*, float);
        (*reinterpret_cast<SetFn**>(iface))[23](iface, to);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool layout_scroll_to_column_of(int index) {
    if (!g_active || !g_panel || index < 0 || index >= static_cast<int>(g_slot.size())) return false;
    __try {
        const float cw = reinterpret_cast<FloatFn>(g_base + 0x1432C70)(g_panel);   // ChildWidth
        if (cw <= 0) return false;
        if (g_slot[static_cast<size_t>(index)] < 0 || g_slot[static_cast<size_t>(index)] >= g_total_slots) return false;
        const int col = g_slot[static_cast<size_t>(index)] / g_rows;
        char* iface   = static_cast<char*>(g_panel) + 0x1F0;
        using SetFn   = void (*)(void*, float);
        (*reinterpret_cast<SetFn**>(iface))[23](iface, col_x(col, cw));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void layout_set_grid(void* grid) {
    g_lo = g_hi = -1;
    g_more = false;
    g_panel = nullptr;
    g_cache.clear();
    g_recs.clear();
    g_last_off = -1.0f;
    g_grid   = grid;
    g_arranged_height = 0;
    g_dirty  = true;
    g_count  = -1;
    g_active = false;
    g_level = 0;
    g_was_brand_mode = false;
    g_brand_mode = false;
    g_brand_gid = 0;
    g_runs.clear();
    g_rep_info.clear();
    g_lim_lo = 0;
    g_lim_hi = -1;
}

// Another grid takes over (the brand menu or the car row, they show the same cars): what was made for the
// old one is dropped, the cars already read are kept.
void layout_switch(void* grid, int level) {
    g_lo = g_hi = -1;
    g_more = false;
    g_panel = nullptr;
    g_last_off = -1.0f;
    g_grid = grid;
    g_level = level;
    g_arranged_height = 0;
    g_recs.clear();
    g_dirty = true;
    g_count = -1;
    g_active = false;
}

int layout_level() { return g_level; }
bool layout_brand_mode() { return g_brand_mode; }
void layout_set_brand(long long gid) { g_brand_gid = gid; }

// The run (brand) the item is in: its id, and whether it is one of the page's buttons. False if there are no brands.
bool layout_run_at(int index, long long* gid, bool* special) {
    if (!g_brand_mode) return false;
    for (const Run& r : g_runs)
        if (index >= r.first && index <= r.last) {
            *gid = r.gid;
            *special = r.gid <= -1000;
            return true;
        }
    return false;
}

// Whether the car at an index is the current one (the garage's "IsCurrent": the car you are driving).
bool car_flag(void* rec, const char* prop) {
    void* b = get_property(rec, prop);
    const bool on = b && *reinterpret_cast<unsigned char*>(static_cast<char*>(b) + 0x28);
    release(b);
    return on;
}

bool layout_is_current(int index) {
    __try {
        if (index < 0 || index >= static_cast<int>(g_recs.size())) return false;
        return car_flag(g_recs[static_cast<size_t>(index)], "IsCurrent");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The first car of the run an item is in (the one the brand menu has a tile for); the item itself without brands.
int layout_run_first(int index) {
    if (!g_brand_mode) return index;
    for (const Run& r : g_runs)
        if (index >= r.first && index <= r.last) return r.first;
    return index;
}

// How many cars the brand of an item has (0 for the page's buttons, and without brands).
int layout_run_count_at(int index) {
    if (!g_brand_mode) return 0;
    for (const Run& r : g_runs)
        if (index >= r.first && index <= r.last) return r.gid <= -1000 ? 0 : r.last - r.first + 1;
    return 0;
}

// The first car of the brand shown at level 1, or -1.
int layout_current_run_first() {
    if (!g_brand_mode) return -1;
    for (const Run& r : g_runs)
        if (r.gid == g_brand_gid) return r.first;
    return -1;
}

// For the tile's texts: a record that has a tile in the brand menu, how many cars its brand has, and if it's the recommended run.
bool layout_rep_info(void* rec, int* count, bool* recommended) {
    const auto it = g_rep_info.find(rec);
    if (it == g_rep_info.end()) return false;
    *count       = it->second.first;
    *recommended = it->second.second;
    return true;
}

bool layout_hides(void* rec) { return g_brand_mode && g_rep_info.find(rec) == g_rep_info.end(); }

void layout_invalidate() { g_dirty = true; }

bool layout_active() { return g_active; }

int layout_group_count() { return g_active ? static_cast<int>(g_groups.size()) : 0; }

int layout_group_of(int index) {
    if (!g_active || g_groups.empty() || index < 0) return -1;
    int lo = 0, hi = static_cast<int>(g_groups.size()) - 1;
    while (lo < hi) {
        const int mid = (lo + hi + 1) / 2;
        if (g_groups[static_cast<size_t>(mid)].first <= index) lo = mid; else hi = mid - 1;
    }
    return lo;
}

std::wstring layout_group_name(int group) {
    if (!g_active || group < 0 || group >= static_cast<int>(g_groups.size())) return L"";
    return g_groups[static_cast<size_t>(group)].name;
}

int layout_neighbour(int index, int dcol, int drow) {
    if (!g_active || index < 0 || index >= static_cast<int>(g_slot.size())) return -1;
    const int s   = g_slot[static_cast<size_t>(index)];
    if (s < 0 || s >= g_total_slots) return -1;
    const int row = s % g_rows, col = s / g_rows;
    const int cols = (g_total_slots + g_rows - 1) / g_rows;
    if (drow) {
        const int r = row + drow;
        if (r < 0 || r >= g_rows) return -1;
        const int t = col * g_rows + r;
        return t < g_total_slots ? g_item_at_slot[static_cast<size_t>(t)] : -1;
    }
    // Sideways: the same row in the next column that has a car there, or the column's last car above it.
    for (int c = col + dcol; c >= 0 && c < cols; c += dcol) {
        for (int r = row; r >= 0; --r) {
            const int t = c * g_rows + r;
            if (t < g_total_slots && g_item_at_slot[static_cast<size_t>(t)] >= 0) return g_item_at_slot[static_cast<size_t>(t)];
        }
    }
    return -1;
}

} // namespace gcm
