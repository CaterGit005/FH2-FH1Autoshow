#include "texts.hpp"

#include "fh2mod_l10n.h"   // FH2_TR, FH2_ADD_TRANSLATIONS (the platform's, API 10)

#include <windows.h>

#include <cstring>

#include "gridcarmenu_l10n.inc"   // l10n/*.po, built in by fh2-mod-platform/tools/l10n/po2inc.py (README.md, "Translating")

namespace gcm {
namespace {

const FH2ModApi* g_api = nullptr;
FH2Mod* g_mod          = nullptr;

std::wstring wide(const char* utf8) {
    if (!utf8 || !*utf8) return L"";
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    std::wstring w(n > 0 ? static_cast<size_t>(n - 1) : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w.data(), n);
    return w;
}

} // namespace

void texts_init(const FH2ModApi* api, FH2Mod* mod) {
    g_api = api, g_mod = mod;
    FH2_ADD_TRANSLATIONS(api, mod, gridcarmenu_translations);   // nothing before platform 2.9.0: English
}

std::wstring text(Text t) {
    if (!g_api) return L"";
    switch (t) {
    // L10N(max=18): the group tab of the page's "Purchase car" / "Rental cars" button, in capitals as the game's tabs
    case kTextBuyCar: return wide(FH2_TR(g_api, g_mod, "tab.BuyCar", "BUY CAR"));
    // L10N(max=18): the group tab of the car the player is driving now, in capitals
    case kTextCurrentCar: return wide(FH2_TR(g_api, g_mod, "tab.CurrentCar", "CURRENT CAR"));
    // L10N(max=18): the group tab of the Autoshow's recommended cars, in capitals
    case kTextRecommended: return wide(FH2_TR(g_api, g_mod, "tab.Recommended", "RECOMMENDED"));
    // L10N(max=18): the group tab of all the other cars, when the list has no sort to group them by, in capitals
    case kTextOtherCars: return wide(FH2_TR(g_api, g_mod, "tab.OtherCars", "OTHER CARS"));
    // L10N(max=18): the group tab of the cars that cost less than 10,000 credits (sorted by value), in capitals
    case kTextUnder10K: return wide(FH2_TR(g_api, g_mod, "tab.Under10K", "UNDER 10K"));
    // L10N(max=20): in the Autoshow's filter menu, beside the game's OWNED: the cars the player doesn't own, in capitals
    case kTextUnowned: return wide(FH2_TR(g_api, g_mod, "filter.Unowned", "UNOWNED"));
    // L10N(max=20): in My Cars' filter menu: only the cars the player marked as favorites, in capitals
    case kTextFavorites: return wide(FH2_TR(g_api, g_mod, "filter.Favorites", "FAVORITES"));
    // L10N(max=30): in My Cars' "Select an Action" menu (A on a car): mark the car as a favorite, in capitals
    case kTextAddFavorite: return wide(FH2_TR(g_api, g_mod, "menu.AddFavorite", "ADD AS FAVORITE"));
    // L10N(max=30): in My Cars' "Select an Action" menu, on a favorite car: unmark it, in capitals
    case kTextRemoveFavorite: return wide(FH2_TR(g_api, g_mod, "menu.RemoveFavorite", "REMOVE FROM FAVORITES"));
    }
    return L"";
}

std::wstring decade_text(long long year) {
    // L10N(max=18): the group tab of the cars of a decade (sorted by year); {decade} is its first year, as 1990
    std::wstring t = g_api ? wide(FH2_TR(g_api, g_mod, "tab.Decade", "{decade}s")) : L"{decade}s";
    const size_t at = t.find(L"{decade}");
    if (at != std::wstring::npos) t.replace(at, 8, std::to_wstring(year));
    return t;
}

// L10N(max=24): under the brand menu: how many cars the selected brand has, in capitals; {count} is the number (2 or more)
// L10N(max=24): the same for a brand with 1 car
std::string available_text(int count) {
    const char* t = "{count} AVAILABLE";
    if (g_api) {
        if (count == 1) t = FH2_TR(g_api, g_mod, "label.AvailableOne", "{count} AVAILABLE");
        else t = FH2_TR(g_api, g_mod, "label.Available", "{count} AVAILABLE");
    }
    std::string s = t && *t ? t : "{count} AVAILABLE";
    const size_t at = s.find("{count}");
    if (at != std::string::npos) s.replace(at, 7, std::to_string(count));
    return s;
}

std::string available_label(int count) {
    std::string s = available_text(count);
    const std::string num = std::to_string(count);
    const size_t at = s.find(num);
    if (at != std::string::npos) s.erase(at, num.size());
    // what is left: "AVAILABLE", " AVAILABLE", "AVAILABLE: " (the number was after it) ...
    while (!s.empty() && (s.back() == ' ' || s.back() == ':')) s.pop_back();
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == ':')) ++start;
    return s.substr(start);
}

} // namespace gcm
