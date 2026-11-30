// Favorite cars. Every address is an offset from the game's base.
//
// - My Cars' action menu (A on a car: "SELECT AN ACTION", game+0xCCF600) gets one more item, the Storefront's own
//   "ADD AS FAVORITE" / "REMOVE FROM FAVORITES" (translated by the game), added to its list just before the menu
//   opens (the call at game+0xCCF8B2). The menu's choice goes to game+0xCCC370(page, action, car); ours (kAction)
//   is handled here.
// - The car filters (game+0xDA8590 builds the list once: label, kind, column, value) get "UNOWNED" and "FAVORITES"
//   after "OWNED". The filter menu hides an entry no car on the page matches, and filters with the car records'
//   GetInt(column) == value (game+0xBBBC70, every record's vtable +0x38): two columns of our own are answered there.
//   The cars' record set must say it has a filter's column (game+0x140C570), so it does for ours too.
//   UNOWNED: an Autoshow car (no CarId: Data_Car's rows) that IsOwned says isn't in the garage; FAVORITES: a garage
//   car (CarId) whose garage Id is a favorite. So each shows only where it can match.
// - Tiles show a heart through page text GridCarMenu_Fav, read by each tile with its car record.
#include "favorites.hpp"

#include "gamecore.hpp"

#include <windows.h>

#include <cstring>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

namespace gcm {
namespace {

const FH2ModApi* g_api = nullptr;
FH2Mod* g_mod          = nullptr;
std::wstring g_ini;
void (*g_log)(const char*, ...) = nullptr;
char* g_b                       = nullptr;
void* (*g_car_page)()           = nullptr;   // the car page (gridcarmenu.cpp), or null

constexpr int kAction          = 0x4743;   // our action's number in the action menu ("GC")
const char kColFavorite[]      = "GCM_Favorite";   // the filters' columns, answered in getint_detour
const char kColUnowned[]       = "GCM_Unowned";

std::mutex g_mu;
std::unordered_set<std::wstring> g_favs;   // the favorite cars' keys (car_key)

// ---- the game's text -----------------------------------------------------------------------------
using LocIdFn  = uint32_t (*)(const char* ids_name);                         // game+0x123D4B0: hash of an IDS_ name
using LocStrFn = void** (*)(void** out, const char* table, uint32_t id);    // game+0x123A570: a LocString
void loc_release(void* s) {
    if (s) (*reinterpret_cast<void (***)(void*)>(s))[3](s);   // vtable +0x18
}
void* loc_string(const char* table, const char* ids) {
    void* s = nullptr;
    const uint32_t id = reinterpret_cast<LocIdFn>(g_b + 0x123D4B0)(ids);
    reinterpret_cast<LocStrFn>(g_b + 0x123A570)(&s, table, id);
    return s;
}
// A display string's text (IDisplayString vtable +0x38), or "".
std::wstring display_text(void* s) {
    const wchar_t* t = s ? (*reinterpret_cast<const wchar_t* (***)(void*)>(s))[7](s) : nullptr;
    return t ? t : L"";
}
// A display string of our own text: a CUserString (vtable game+0x2EB0EA0; text +0x08, its capacity +0x10, references
// +0x14), filled by game+0x12467B0(string, text, -1). With one reference, for loc_release.
void* user_string(const std::wstring& text) {
    auto* s = static_cast<char*>(reinterpret_cast<void* (*)(size_t)>(g_b + 0x3229C0)(0x18));
    if (!s) return nullptr;
    *reinterpret_cast<void**>(s)      = g_b + 0x2EB0EA0;
    *reinterpret_cast<void**>(s + 8)  = nullptr;
    *reinterpret_cast<uint64_t*>(s + 0x10) = 0;
    reinterpret_cast<void (*)(void*, const wchar_t*, int)>(g_b + 0x12467B0)(s, text.c_str(), -1);
    (*reinterpret_cast<void (***)(void*)>(s))[2](s);   // AddRef
    return s;
}

// ---- which car ------------------------------------------------------------------------------------
using GetIntFn = int (*)(void* record, const char* column);
GetIntFn g_getint_orig = nullptr;

// A column a record doesn't have reads as INT_MAX (an Autoshow car's CarId).
bool is_garage_car(void* rec) {
    const int car = g_getint_orig(rec, "CarId");
    return car > 0 && car != 0x7FFFFFFF;
}

// The favorite's key: the garage car's Id (its row in the profile's garage).
std::wstring car_key(void* rec) { return L"Id:" + std::to_wstring(g_getint_orig(rec, "Id")); }

bool is_favorite(void* rec) {
    if (!is_garage_car(rec)) return false;
    const std::wstring k = car_key(rec);
    std::lock_guard<std::mutex> lk(g_mu);
    return g_favs.count(k) != 0;
}

void load_favorites() {
    std::vector<wchar_t> buf(65536);
    const DWORD n = GetPrivateProfileSectionW(L"Favorites", buf.data(), static_cast<DWORD>(buf.size()), g_ini.c_str());
    std::lock_guard<std::mutex> lk(g_mu);
    for (const wchar_t* p = buf.data(); p < buf.data() + n && *p; p += wcslen(p) + 1) {
        std::wstring line(p);
        const size_t eq = line.find(L'=');
        if (eq != std::wstring::npos && line.substr(eq + 1) != L"0") g_favs.insert(line.substr(0, eq));
    }
}

// The car page's list made again, as when the filter menu closes (game+0xCABDF0): the filters applied again (the
// predicate game+0xDB7720 makes from the page's filters at +0xA28, applied to its records at +0x428 by
// game+0x140C670 if any car passes, game+0x140EF70 counting them), then its sort (+0xA14) by game+0xCB5040. The tiles
// are made again, so a heart shows or goes, and a Favorites filter in use drops a car taken out of the favorites.
void refresh_page(void* page) {
    auto* p       = static_cast<char*>(page);
    void* filters = *reinterpret_cast<void**>(p + 0xA28);
    void* records = *reinterpret_cast<void**>(p + 0x428);
    if (filters && records) {
        alignas(16) unsigned char pred[0x40] = {};   // a std::function; its implementation at +0x18
        reinterpret_cast<void* (*)(void*, void*)>(g_b + 0xDB7720)(filters, pred);
        if (reinterpret_cast<int (*)(void*, void*)>(g_b + 0x140EF70)(records, pred) > 0 &&
            reinterpret_cast<bool (*)(void*, void*)>(g_b + 0x140C670)(records, pred))
            p[0x430] = 1;
        void* impl = *reinterpret_cast<void**>(pred + 0x18);
        if (impl) (*reinterpret_cast<void (***)(void*, bool)>(impl))[4](impl, impl != static_cast<void*>(pred));
    }
    reinterpret_cast<void (*)(void*, int)>(g_b + 0xCB5040)(page, *reinterpret_cast<int*>(p + 0xA14));
}

void toggle_favorite(void* rec) {
    if (!is_garage_car(rec)) return;
    const std::wstring k = car_key(rec);
    bool now;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        now = !g_favs.count(k);
        if (now) g_favs.insert(k);
        else g_favs.erase(k);
    }
    WritePrivateProfileStringW(L"Favorites", k.c_str(), now ? L"1" : nullptr, g_ini.c_str());
    if (void* page = g_car_page ? g_car_page() : nullptr) refresh_page(page);
    if (g_log) g_log("%s favorites", now ? "added a car to" : "removed a car from");
}

// ---- GetInt: our two columns ----------------------------------------------------------------------
int getint_body(void* rec, const char* column) {
    if (column == kColFavorite) return is_favorite(rec) ? 1 : 0;
    // an Autoshow car (Data_Car's, no CarId) not in the garage
    return !is_garage_car(rec) && g_getint_orig(rec, "IsOwned") == 0 ? 1 : 0;
}
int getint_detour(void* rec, const char* column) {
    if (column != kColFavorite && column != kColUnowned) return g_getint_orig(rec, column);
    __try {
        return getint_body(rec, column);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// game+0x140C570(record set, column): whether the cars have the column; a filter on one they don't is left out.
using HasColFn = bool (*)(void* records, const char* column);
HasColFn g_hascol_orig = nullptr;
bool hascol_detour(void* records, const char* column) {
    return column == kColFavorite || column == kColUnowned || g_hascol_orig(records, column);
}

// ---- the filter list -------------------------------------------------------------------------------
struct FilterEntry {   // 0x20 bytes, as game+0xDA8590 builds them
    void* label;       // LocString
    int kind;          // 3: an on/off filter
    uint8_t hidden;    // no car on the page matches (game+0xC967A0 sets it)
    uint8_t flag;
    uint16_t pad;
    const char* column;
    int value;
    int pad2;
};
static_assert(sizeof(FilterEntry) == 0x20, "filter entry");
struct EntryVector {
    FilterEntry *begin, *end, *cap;
};
using BuildFn    = void* (*)(EntryVector* out);
using PushFn     = void (*)(EntryVector* v, const FilterEntry* e);   // game+0xDF06C0, copies (and refs the label)
BuildFn g_build_orig = nullptr;

void add_filters(EntryVector* v) {
    const FilterEntry* owned = nullptr;
    for (FilterEntry* e = v->begin; e != v->end; ++e)
        if (e->column && std::strcmp(e->column, "IsOwned") == 0) owned = e;
    if (!owned) return;
    const size_t at = static_cast<size_t>(owned - v->begin) + 1;
    const int kind  = owned->kind;
    // FAVORITES: the game's own "Favorites" (Clan.str, translated), in capitals as OWNED and AFFORDABLE are.
    // UNOWNED: the game has no such text, so it's English.
    void* fav_loc = loc_string("Clan", "IDS_Favorites");
    std::wstring fav = display_text(fav_loc);
    loc_release(fav_loc);
    if (fav.empty()) fav = L"Favorites";
    CharUpperBuffW(fav.data(), static_cast<DWORD>(fav.size()));
    for (auto [text, column] : {std::pair<std::wstring, const char*>{fav, kColFavorite}, {L"UNOWNED", kColUnowned}}) {
        FilterEntry e{};
        e.label  = user_string(text);
        e.kind   = kind;
        e.column = column;
        e.value  = 1;
        reinterpret_cast<PushFn>(g_b + 0xDF06C0)(v, &e);
        loc_release(e.label);
        // ... moved from the end to just after OWNED (the entries are only moved, so their bytes can be)
        const size_t n = static_cast<size_t>(v->end - v->begin);
        if (at < n - 1) {
            FilterEntry last;
            std::memcpy(&last, &v->begin[n - 1], sizeof last);
            std::memmove(&v->begin[at + 1], &v->begin[at], (n - 1 - at) * sizeof(FilterEntry));
            std::memcpy(&v->begin[at], &last, sizeof last);
        }
    }
}
void* build_detour(EntryVector* out) {
    void* r = g_build_orig(out);
    __try {
        add_filters(out);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_log) g_log("couldn't add the Unowned and Favorites filters");
    }
    return r;
}

// ---- the action menu -------------------------------------------------------------------------------
// game+0xCCF8B2 calls game+0xD09D00(page, &title, &message, list + 0x38), which opens the menu with the items in
// `list`. Each item: game+0xCBE780(&item, &action, &label); the list's vtable +0x40 adds it at an index (its count,
// [[list+0x50]+0x30], for the end).
using ShowFn = void* (*)(void* page, void** title, void** message, void* list_items);
ShowFn g_show_orig = nullptr;
void* g_menu_car   = nullptr;   // the car the menu is open for (game+0xCCF600's record)

void add_menu_item(void* list, void* car) {
    void* label = loc_string("Storefront", is_favorite(car) ? "IDS_RemoveAsFavorite" : "IDS_AddAsFavorite");
    int action  = kAction;
    void* item  = nullptr;
    reinterpret_cast<void** (*)(void**, int*, void**)>(g_b + 0xCBE780)(&item, &action, &label);
    if (item) {
        const int count = *reinterpret_cast<int*>(*reinterpret_cast<char**>(static_cast<char*>(list) + 0x50) + 0x30);
        (*reinterpret_cast<void (***)(void*, int, void*)>(list))[8](list, count, item);
        release(item);
    }
    loc_release(label);
}
void* show_detour(void* page, void** title, void** message, void* list_items) {
    void* car = g_menu_car;
    if (car && is_garage_car(car)) {
        __try {
            add_menu_item(static_cast<char*>(list_items) - 0x38, car);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            if (g_log) g_log("couldn't add Add as favorite to the menu");
        }
    }
    return g_show_orig(page, title, message, list_items);
}

// game+0xCCF600(page, car): builds and opens the menu; the car is kept for show_detour.
using MenuFn = void (*)(void* page, void* car);
MenuFn g_menu_orig = nullptr;
void menu_detour(void* page, void* car) {
    g_menu_car = car;
    g_menu_orig(page, car);
    g_menu_car = nullptr;
}

// game+0xCCC370(page, action, car): the chosen action.
using ActFn = void (*)(void* page, int action, void* car);
ActFn g_act_orig = nullptr;
void act_detour(void* page, int action, void* car) {
    if (action != kAction) return g_act_orig(page, action, car);
    __try {
        toggle_favorite(car);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// ---- the heart -------------------------------------------------------------------------------------
void fav_text(void*, void* rec, char* out, size_t size) {
    out[0] = 0;
    __try {
        if (rec && class_name(rec) == "CarRecord" && is_favorite(rec)) std::snprintf(out, size, "1");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
    }
}

} // namespace

void favorites_init(const FH2ModApi* api, FH2Mod* mod, const wchar_t* ini, void (*log)(const char*, ...),
                    void* (*car_page)()) {
    g_api = api, g_mod = mod, g_ini = ini, g_log = log, g_car_page = car_page;
    load_favorites();
    if (api->api_version >= 11) api->add_page_text(mod, "GridCarMenu_Fav", &fav_text, nullptr);
}

bool favorites_install(char* base) {
    g_b = base;
    struct H {
        const char* name;
        uint32_t rva;
        void* detour;
        void** orig;
        bool call;
    } hooks[] = {
        {"Record::GetInt (filter columns)", 0xBBBC70, reinterpret_cast<void*>(&getint_detour), reinterpret_cast<void**>(&g_getint_orig), false},
        {"RecordSet::HasColumn (filter columns)", 0x140C570, reinterpret_cast<void*>(&hascol_detour), reinterpret_cast<void**>(&g_hascol_orig), false},
        {"car filters list", 0xDA8590, reinterpret_cast<void*>(&build_detour), reinterpret_cast<void**>(&g_build_orig), false},
        {"My Cars action menu", 0xCCF600, reinterpret_cast<void*>(&menu_detour), reinterpret_cast<void**>(&g_menu_orig), false},
        {"My Cars action menu: open", 0xCCF8B2, reinterpret_cast<void*>(&show_detour), reinterpret_cast<void**>(&g_show_orig), true},
        {"My Cars action menu: choice", 0xCCC370, reinterpret_cast<void*>(&act_detour), reinterpret_cast<void**>(&g_act_orig), false},
    };
    FH2Hook* made[6] = {};
    bool ok = true;
    for (size_t i = 0; i < 6; ++i) {
        const H& h = hooks[i];
        made[i]    = h.call ? g_api->hook_call(g_mod, h.name, base + h.rva, h.detour, h.orig)
                            : g_api->hook_function(g_mod, h.name, base + h.rva, h.detour, h.orig);
        ok = ok && made[i];
    }
    if (!ok) {
        if (g_log) g_log("favorites are off: the game's code isn't as expected");
        return false;
    }
    for (FH2Hook* h : made) g_api->enable_hooks(g_mod, h);
    return true;
}

} // namespace gcm
