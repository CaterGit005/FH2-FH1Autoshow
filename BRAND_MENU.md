# GridCarMenu: menú de marcas (versión de prueba)

Al abrir el autoshow, Mis coches o el selector de coche de una carrera (si los coches están ordenados por
fabricante), primero sale un menú con las marcas. Al entrar en una marca sale la pantalla original de FH2
(coche en grande, estadísticas) con una fila de los coches de esa marca. Si el orden no es por fabricante no hay
marcas y se ve la pantalla original con todos los coches en la fila.

## Controles
- D-pad: moverse por las marcas / por los coches de la marca.
- **A** entra en la marca (comando 0x12 = 18). **B** vuelve al menú de marcas (comando 0x2D = 45); en el menú de
  marcas B sale de la pantalla como siempre. LB y RB no hacen nada (tampoco el "fabricante anterior / siguiente").
- Los números se pueden cambiar en `fh2-mods/FH1Autoshow.ini` (decimal):

      [FH1Autoshow]
      CmdSelect=18
      CmdBack=45

  Poniendo 0 en alguno, LB / RB vuelven a servir para entrar / volver. Cada botón pulsado en la página del coche se
  anota en `platform.log` ("command 0x.. (n) pressed on ...").

## Número de coches de la marca
Debajo del menú, a la derecha, sale el número de coches de la marca seleccionada ("12 DISPONIBLES"), con letras
blancas sobre el mismo fondo translúcido de los tiles. El texto sale en el idioma de Windows (el juego lo sigue):
inglés, español, francés, alemán, italiano, portugués, neerlandés, sueco, danés, noruego, finés, polaco, checo,
húngaro, turco, ruso, japonés, coreano y chino. Si el juego va en otro idioma que Windows, ponlo en
`fh2-mods/FH1Autoshow.ini` con el código de dos letras:

      [FH1Autoshow]
      Language=es

## Archivos cambiados respecto al repo original
src/layout.cpp, src/layout.hpp, src/gridcarmenu.cpp, tools/gen_carselect.py, xaml/A_CarSelect.xaml,
xaml/parts/resources.xamlpart, xaml/parts/host.xamlpart (nuevo), xaml/parts/row.xamlpart (nuevo).
xaml/parts/frame.xamlpart y xaml/parts/lists.xamlpart ya no se usan (se pueden borrar).
