GridCarMenu for Forza Horizon 2 (Azimuth)
=========================================

Shows the Autoshow (Buy Car), My Cars and the race car picker as a grid of car
tiles grouped like Forza Horizon 6: each manufacturer, class, decade, price band
or championship starts a new column, with a tab strip over the grid. The car
you're driving has its own group, after Buy Car. A list that comes unsorted
(some race car pickers) is sorted by manufacturer; X picks another sort.

Install
-------
Extract this zip into your Azimuth folder (the one with azimuth.exe), so that
you end up with:

    azimuth.exe
    DWrite.dll                FH2 Mod Platform
    fh2-mods\GridCarMenu.dll

The platform is DWrite.dll only, since Azimuth 1.0.3 no longer loads
d3dcompiler_47.dll. One left from an older mod can stay; it's simply not used.
If you already have a newer FH2 Mod Platform from another mod, keep the newer
DWrite.dll.

Favorite cars
-------------
In My Cars, press A on a car and choose ADD AS FAVORITE (or REMOVE FROM
FAVORITES). Favorites have a heart on their tile, and My Cars' filter menu
has FAVORITES. The Autoshow's filter menu has UNOWNED, next to OWNED.

Controls on the car pages
-------------------------
    D-pad / left stick   move around the grid
    LB / RB              previous / next group
    Right stick          switch the stats between bars and numbers

Settings
--------
In game: Pause > MODS > YOUR MODS > GridCarMenu:
    Grid car menu   switches the mod off
    Car pictures    each car seen from the Front or from the Side
Both take effect after a restart. They're kept in fh2-mods\GridCarMenu.ini.
The log is fh2-mods\platform.log.

Uninstall
---------
Delete fh2-mods\GridCarMenu.dll (and GridCarMenu.ini).
