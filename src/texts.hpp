// The mod's own text on the car pages (group tabs, a filter), in the game's language: translated by the platform
// (API 10) from l10n/*.po, built into the DLL; English on an older platform or without a translation.
#pragma once

#include "fh2mod.h"

#include <string>

namespace gcm {

enum Text {
    kTextBuyCar, kTextCurrentCar, kTextRecommended, kTextOtherCars, kTextUnder10K,
    kTextUnowned, kTextFavorites, kTextAddFavorite, kTextRemoveFavorite
};

// From fh2mod_init, right after register_mod: the translations.
void texts_init(const FH2ModApi* api, FH2Mod* mod);

// A text in the game's language now.
std::wstring text(Text t);

// A decade's tab: "1990s".
std::wstring decade_text(long long year);

// The label under the brand menu, "12 AVAILABLE", in the game's language (UTF-8): from l10n/*.po, English where there is no
// translation or on a platform older than 2.9.0.
std::string available_text(int count);

// The same text without the number, "AVAILABLE": for the header of the manufacturer select, where the number has a box of its own.
std::string available_label(int count);

} // namespace gcm
