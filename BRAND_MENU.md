# GridCarMenu: menú de marcas (versión de prueba)

Al abrir el autoshow, Mis coches o el selector de coche de una carrera (si los coches están ordenados por
fabricante), primero sale un menú con las marcas. Al entrar en una marca sale la pantalla original de FH2
(coche en grande, estadísticas) con una fila de los coches de esa marca. Si el orden no es por fabricante no hay
marcas y se ve la pantalla original con todos los coches en la fila.

## Controles
- D-pad: moverse por las marcas / por los coches de la marca.
- Mientras `CmdSelect` y `CmdBack` no estén en `fh2-mods/GridCarMenu.ini`: **RB** entra en la marca y **LB** vuelve.
- Con los dos puestos, A entra, B vuelve, y LB / RB no hacen nada (se anula también el "fabricante anterior / siguiente" del juego).
- Para saber los números: pulsa A sobre una marca y B en la fila de coches, y busca en `platform.log` las líneas
  "command 0x.. (n) pressed on ...". El número entre paréntesis (decimal) es el que va en el ini:

      [GridCarMenu]
      CmdSelect=<número de A>
      CmdBack=<número de B>

## Archivos cambiados respecto al repo original
src/layout.cpp, src/layout.hpp, src/gridcarmenu.cpp, tools/gen_carselect.py, xaml/A_CarSelect.xaml,
xaml/parts/resources.xamlpart, xaml/parts/host.xamlpart (nuevo), xaml/parts/row.xamlpart (nuevo).
xaml/parts/frame.xamlpart y xaml/parts/lists.xamlpart ya no se usan (se pueden borrar).
