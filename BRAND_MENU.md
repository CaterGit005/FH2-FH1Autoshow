# GridCarMenu: menú de marcas (versión de prueba)

Al abrir el autoshow, Mis coches o el selector de coche de una carrera (si los coches están ordenados por
fabricante), primero sale un menú con las marcas. Al entrar en una marca sale la pantalla original de FH2
(coche en grande, estadísticas) con una fila de los coches de esa marca. Si el orden no es por fabricante no hay
marcas y se ve la pantalla original con todos los coches en la fila.

## Controles (esta versión de prueba)
- D-pad: moverse por las marcas / por los coches de la marca.
- **RB**: entrar en la marca seleccionada. **LB**: volver al menú de marcas.
- A y B todavía no están conectados: el juego los usa con su código interno, que no conocemos.
  Cada botón pulsado se anota en `platform.log` ("command 0x.. pressed"). Pulsa A y B una vez en la pantalla
  de marcas, mira el log, y pon los números en `fh2-mods/GridCarMenu.ini`:

      [GridCarMenu]
      CmdSelect=<número de A, en decimal>
      CmdBack=<número de B, en decimal>

  (0x15 en hexadecimal es 21 en decimal.) Con eso A entra en la marca y B vuelve a las marcas.

## Archivos cambiados respecto al repo original
src/layout.cpp, src/layout.hpp, src/gridcarmenu.cpp, tools/gen_carselect.py, xaml/A_CarSelect.xaml,
xaml/parts/resources.xamlpart, xaml/parts/host.xamlpart (nuevo), xaml/parts/row.xamlpart (nuevo).
xaml/parts/frame.xamlpart y xaml/parts/lists.xamlpart ya no se usan (se pueden borrar).
