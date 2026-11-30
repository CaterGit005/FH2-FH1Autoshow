# GridCarMenu: menú de marcas (versión de prueba)

Al abrir el autoshow, Mis coches o el selector de coche de una carrera (si los coches están ordenados por
fabricante), primero sale un menú con las marcas. Al entrar en una marca sale la pantalla original de FH2
(coche en grande, estadísticas) con una fila de los coches de esa marca. Si el orden no es por fabricante no hay
marcas y se ve la pantalla original con todos los coches en la fila.

## Controles
- D-pad: moverse por las marcas / por los coches de la marca.
- **A** entra en la marca seleccionada; **B** vuelve al menú de marcas. Sus códigos internos son una suposición
  (A = 15, B = 16); **RB** entra y **LB** vuelve siempre, por si acaso.
- Si A o B no hacen lo esperado, mira `platform.log`: cada botón pulsado se anota como
  "command 0x.. (n) pressed on <elemento>". Pon los números buenos (en decimal) en `fh2-mods/GridCarMenu.ini`:

      [GridCarMenu]
      CmdSelect=<número de A>
      CmdBack=<número de B>

## Archivos cambiados respecto al repo original
src/layout.cpp, src/layout.hpp, src/gridcarmenu.cpp, tools/gen_carselect.py, xaml/A_CarSelect.xaml,
xaml/parts/resources.xamlpart, xaml/parts/host.xamlpart (nuevo), xaml/parts/row.xamlpart (nuevo).
xaml/parts/frame.xamlpart y xaml/parts/lists.xamlpart ya no se usan (se pueden borrar).
