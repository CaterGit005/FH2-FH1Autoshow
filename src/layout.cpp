#include "layout.hpp"

#include "gamecore.hpp"
#include "texts.hpp"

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
void (*g_on_built)() = nullptr;
void (*g_on_unsorted)() = nullptr;   // 4 or more cars in no order the groups know: the mod asks the page to sort them   // the groups were (re)worked out: the mod refreshes what shows them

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
    bool current     = false;   // the car the player is in
    long long make = 0, cls = 0, year = 0, decade = 0, bucket = 0, price = 0, value = 0, band = 0;
    std::wstring make_name, bucket_name;   // for the group tabs
};

// The groups in order, for the tab strip: the first car of each and its name.
struct Group {
    int first;
    std::wstring name;
    int kind;   // GroupKind
};
std::vector<Group> g_groups;
int g_sort = -1;   // the sort the cars were last found in (keys in build_layout): kept while a filter changes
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
const wchar_t* const kBandName[]         = {L"", L"10K - 25K", L"25K - 50K", L"50K - 100K", L"100K - 250K",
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
        {
            void* b   = get_property(rec, "IsCurrent");
            c.current = b && *reinterpret_cast<unsigned char*>(static_cast<char*>(b) + 0x28);
            release(b);
        }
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
    g_total_slots = 0;
    if (got < 0) {
        g_recs.clear();
        if (g_log) g_log("couldn't read the cars; the grid is laid out without groups");
        return;
    }
    const int n = static_cast<int>(cars.size());
    g_count     = n;

    // The leading recommended cars, then the rest grouped by the key with the fewest runs.
    // The page's buttons first (buy a car, rental cars: a group of their own, as Forza Horizon 6 has it), then the
    // recommended cars (another), then the rest.
    int specials = 0;
    while (specials < n && cars[static_cast<size_t>(specials)].special) ++specials;
    int cur = specials;   // the current car (the sort puts it first, see gridcarmenu.cpp): a group of its own
    while (cur < n && cars[static_cast<size_t>(cur)].current) ++cur;
    int head = cur;
    while (head < n && cars[static_cast<size_t>(head)].recommended) ++head;
    if (head == n) head = cur;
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
        // Too few cars to tell the sort by (a championship's race picker can have two or three): they're grouped by
        // the sort found last, or by manufacturer, so the page's button still gets its own group and the tabs show.
        if (best < 0 && rest >= 1 && rest < 4) best = g_sort >= 0 ? g_sort : 0;
    }
    if (best >= 0) best_runs = runs_of(best);
    if (best < 0 && rest >= 4 && g_on_unsorted) g_on_unsorted();   // the page sorts them; the groups come next time
    // Still no key: the buy button and the current car keep their groups, and the rest is one.
    const bool one_rest = best < 0 && rest >= 1 && head > 0;
    if ((best < 0 && !one_rest) || rest < 1) {
        if (g_log) g_log("%d cars, no grouping in this order", n);
        return;   // continuous, as the game lays it out
    }
    if (one_rest) best_runs = 1;

    g_slot.resize(static_cast<size_t>(n));
    std::vector<char> group_start;   // per column: a group starts in it
    int s = 0;
    for (int i = 0; i < n; ++i) {
        const bool starts = i == 0 || (i == specials && specials > 0) || (i == cur && cur > specials) ||
                            (i == head && head > cur) ||
                            (i > head && !one_rest && cars[static_cast<size_t>(i)].*keys[best] != cars[static_cast<size_t>(i - 1)].*keys[best]);
        if (starts && s % g_rows) s += g_rows - s % g_rows;
        if (starts) {
            const Car& c = cars[static_cast<size_t>(i)];
            static const wchar_t* const kClass[] = {L"D", L"C", L"B", L"A", L"S1", L"S2", L"X"};
            std::wstring name;
            int kind = kGroupCars;
            if (i < specials) name = text(kTextBuyCar), kind = kGroupBuy;
            else if (i < cur) name = text(kTextCurrentCar), kind = kGroupCurrent;
            else if (i < head) name = text(kTextRecommended), kind = kGroupRecommended;
            else if (one_rest) name = text(kTextOtherCars);
            else if (best == 0) name = c.make_name;
            else if (best == 1) name = c.cls >= 0 && c.cls < 7 ? kClass[c.cls] : L"?";
            else if (best == 2) name = decade_text(c.decade * 10);
            else if (best == 4) name = c.band == 0 ? text(kTextUnder10K) : kBandName[c.band];
            else name = c.bucket_name;
            g_groups.push_back({i, name, kind});
        }
        if (s % g_rows == 0) group_start.push_back(starts ? 1 : 0);
        g_slot[static_cast<size_t>(i)] = s++;
    }
    g_total_slots = s;
    g_tight.assign(group_start.size(), 0);
    for (size_t c = 1; c < group_start.size(); ++c) g_tight[c] = g_tight[c - 1] + (group_start[c] ? 0 : 1);
    g_item_at_slot.assign(static_cast<size_t>(s), -1);
    for (int i = 0; i < n; ++i) g_item_at_slot[static_cast<size_t>(g_slot[static_cast<size_t>(i)])] = i;
    g_active = true;
    if (g_on_built) g_on_built();
    if (g_log) g_log("%d cars in %d groups by %s (%d buy, current or recommended first), %d columns", n, best_runs,
                     one_rest ? "none" : names[best], head, (s + g_rows - 1) / g_rows);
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

int g_focus = -1;   // the selected car (gridcarmenu.cpp tells): its column is made first

// The items in the column of item `index` (items are in slot order, so they're next to each other).
void column_items(int index, int* first, int* last) {
    const int col = g_slot[static_cast<size_t>(index)] / g_rows;
    int a = index, b = index;
    while (a > 0 && g_slot[static_cast<size_t>(a - 1)] / g_rows == col) --a;
    while (b + 1 < static_cast<int>(g_slot.size()) && g_slot[static_cast<size_t>(b + 1)] / g_rows == col) ++b;
    *first = a, *last = b;
}

bool realized_range(void* panel, int* first, int* last) {
    int vlo, vhi;
    if (!on_screen_items(panel, &vlo, &vhi)) return false;
    const int n     = static_cast<int>(g_slot.size());
    const int ahead = kAheadColumns * g_rows;
    const int tlo = std::max(0, vlo - ahead), thi = std::min(n - 1, vhi + ahead);
    // The selected car's column (or the first on screen) at once: it takes the focus. Then one tile a frame: first
    // the rest of the screen, then ahead. After a jump (LB/RB held down) the screen fills over a few frames instead of
    // every tile being made in one.
    const int anchor = (g_focus >= vlo && g_focus <= vhi) ? g_focus : vlo;
    int clo, chi;
    column_items(anchor, &clo, &chi);
    int lo, hi;
    if (g_lo < 0 || g_hi < vlo - 1 || g_lo > vhi + 1) {
        lo = clo, hi = chi;   // a jump past what's made
    } else {
        lo = std::min(std::max(tlo, g_lo), clo);
        hi = std::max(std::min(thi, g_hi), chi);
    }
    if (hi < vhi) ++hi;
    else if (lo > vlo) --lo;
    else if (hi < thi && (lo <= tlo || hi - vhi <= vlo - lo)) ++hi;   // ahead, on the side that has fewer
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
    // game+0x154DF60 UIElement::InvalidateMeasure (flag 4 at +0x128, the measure queue): the panel's next measure, where
    // its tiles are made, makes the next one. (InvalidateArrange, game+0x15356A0, only lays out the ones it has.)
    if (!g_more || !g_panel) return;
    g_more = false;
    __try {
        reinterpret_cast<void (*)(void*)>(g_base + 0x154DF60)(g_panel);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void layout_set_poke(void (*poke)()) { g_poke = poke; }
void layout_set_focus(int index) { g_focus = index; }
void layout_set_on_built(void (*fn)()) { g_on_built = fn; }
void layout_set_on_unsorted(void (*fn)()) { g_on_unsorted = fn; }


// The panel's IScrollInfo (at +0x1F0), slot 23: SetHorizontalOffset(iface, float), which clamps it to the extent.
// The width of the four whole columns the grid shows (of its 1396 px): the D-pad keeps the selected car in them, so
// the half column at the right edge is always the next one.
constexpr float kClearWidth = 1235.0f;

bool layout_reveal(int index) {
    if (!g_active || !g_panel || index < 0 || index >= static_cast<int>(g_slot.size()) || g_tight.empty()) return false;
    __try {
        const float cw  = reinterpret_cast<FloatFn>(g_base + 0x1432C70)(g_panel);   // ChildWidth
        const float off = *reinterpret_cast<float*>(static_cast<char*>(g_panel) + 0x274);
        if (cw <= 0) return false;
        const int col = g_slot[static_cast<size_t>(index)] / g_rows;
        const float x = col_x(col, cw);
        float to      = off;
        if (x < off - 0.5f) {
            to = x;   // left: its column becomes the first one
        } else if (x + cw > off + kClearWidth + 0.5f) {
            // right: the first column whose start leaves this one inside the clear area
            const int cols = static_cast<int>(g_tight.size());
            int c          = 0;
            while (c < cols && col_x(c, cw) < x + cw - kClearWidth - 0.5f) ++c;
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
    g_focus = -1;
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
}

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

int layout_group_kind(int group) {
    if (!g_active || group < 0 || group >= static_cast<int>(g_groups.size())) return kGroupCars;
    return g_groups[static_cast<size_t>(group)].kind;
}

int layout_neighbour(int index, int dcol, int drow) {
    if (!g_active || index < 0 || index >= static_cast<int>(g_slot.size())) return -1;
    const int s   = g_slot[static_cast<size_t>(index)];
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
