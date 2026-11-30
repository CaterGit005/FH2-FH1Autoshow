// Favorite cars: "Add as favorite" in My Cars' action menu (A on a car), a heart on their tiles, and the filters
// "Favorites" (My Cars) and "Unowned" (Autoshow). The favorites are kept in GridCarMenu.ini by each car's garage Id.
#pragma once

#include "fh2mod.h"

namespace gcm {

// From fh2mod_init: the favorites from the ini and the tiles' heart (page text GridCarMenu_Fav). `ini` is GridCarMenu.ini.
// `car_page`: the car page that's open (CarSelect), or null.
void favorites_init(const FH2ModApi* api, FH2Mod* mod, const wchar_t* ini, void (*log)(const char*, ...),
                    void* (*car_page)());

// From the hook thread once the game's code is there: the hooks. Returns false if any couldn't be made.
bool favorites_install(char* base);

} // namespace gcm
