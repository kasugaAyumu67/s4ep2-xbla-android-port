# Lectores de la estructura de vista (0x824F1378)

Generado el 2026-12-06 desde codegen-generated (app/generated). Cada fila es un sitio que calcula la direccion de
la estructura (addi ...,4984) y los desplazamientos que lee o escribe a traves de ese registro. Es un mapeo estatico:
lo que cada funcion hace con esos valores todavia no esta confirmado. Se confirma con la sonda s4_struct_probe.

| Funcion | Archivo | Linea | Desplazamientos | Nota |
|---|---|---|---|---|
| sub_8249B880 | renut_recomp.0.cpp | 39284 | 44,  48,  52,  56 | sin confirmar |
| sub_821D9CE0 | renut_recomp.1.cpp | 10611 | 16 | sin confirmar |
| sub_82108C10 | renut_recomp.12.cpp | 2795 | 16 | sin confirmar |
| sub_821DA7B8 | renut_recomp.12.cpp | 11015 | 16 | sin confirmar |
| sub_8212B6B8 | renut_recomp.14.cpp | 4064 | 4,  68,  72 | sin confirmar |
| sub_821D9F60 | renut_recomp.14.cpp | 10908 | 16 | sin confirmar |
| sub_82493930 | renut_recomp.14.cpp | 37861 | 80,  84 | sin confirmar |
| sub_8215B778 | renut_recomp.16.cpp | 5950 | 40 | sin confirmar |
| sub_821644F8 | renut_recomp.16.cpp | 6513 | 4,  68,  72 | sin confirmar |
| sub_82488C98 | renut_recomp.16.cpp | 37785 | 0,  4,  8,  12,  16,  20,  24,  28,  32,  36,  40,  44,  48,  52,  56,  68,  72,  76,  80 | vista: escribe la estructura (unico lector de XGetVideoMode) |
| sub_821DA850 | renut_recomp.17.cpp | 10792 | 16 | sin confirmar |
| sub_820E52A0 | renut_recomp.23.cpp | 1403 | 16 | sin confirmar |
| sub_82491F20 | renut_recomp.23.cpp | 36490 | 0,  4 | sin confirmar |
| sub_82492320 | renut_recomp.25.cpp | 37227 | 0,  4 | sin confirmar |
| sub_8218FB58 | renut_recomp.26.cpp | 7920 | 40 | pase de render: lee +40, llama dos veces a sub_821DAE18 (viewport 1280x720) |
| sub_8218FB58 | renut_recomp.26.cpp | 8585 | 40 | pase de render: lee +40, llama dos veces a sub_821DAE18 (viewport 1280x720) |
| sub_820FEE68 | renut_recomp.27.cpp | 2389 | 32,  36 | sin confirmar |
| sub_82493DB0 | renut_recomp.28.cpp | 37339 | 72,  76 | sin confirmar |
| sub_82190AC8 | renut_recomp.29.cpp | 8264 | 4 | sin confirmar |
| sub_8249CC00 | renut_recomp.3.cpp | 38440 | 4 | sin confirmar |
| sub_82161D10 | renut_recomp.30.cpp | 6121 | 16 | sin confirmar |
| sub_820D1AC8 | renut_recomp.32.cpp | 611 | 16 | sin confirmar |
| sub_82115E80 | renut_recomp.32.cpp | 3245 | 32 | sin confirmar |
| sub_82153CC8 | renut_recomp.35.cpp | 5699 | 4 | sin confirmar |
| sub_824986E0 | renut_recomp.38.cpp | 38122 | 0,  4 | sin confirmar |
| sub_82100920 | renut_recomp.39.cpp | 2522 | 16 | sin confirmar |
| sub_82191200 | renut_recomp.39.cpp | 8371 | 0,  4 | sin confirmar |
| sub_821D9E20 | renut_recomp.40.cpp | 10733 | 16 | sin confirmar |
| sub_82494268 | renut_recomp.40.cpp | 37841 | 80 | llama a sub_82489E70 (proyeccion); llamada desde sub_82493930 y sub_82493DB0 |
| sub_8249B918 | renut_recomp.40.cpp | 38307 | 44,  48,  52,  56 | sin confirmar |
| sub_82488958 | renut_recomp.42.cpp | 37992 | 24 | sin confirmar |
| sub_82492198 | renut_recomp.43.cpp | 37412 | 0,  4 | sin confirmar |
| sub_82491998 | renut_recomp.5.cpp | 37185 | 4 | sin confirmar |
| sub_820FF0C0 | renut_recomp.52.cpp | 2326 | 32,  36 | sin confirmar |
| sub_821660A0 | renut_recomp.54.cpp | 6279 | 68,  72 | sin confirmar |
| sub_820D15E0 | renut_recomp.55.cpp | 575 | 16 | sin confirmar |
| sub_8212B4F8 | renut_recomp.55.cpp | 4038 | 4,  68,  72 | sin confirmar |
| sub_82154968 | renut_recomp.55.cpp | 5766 | 40 | sin confirmar |
| sub_82489E70 | renut_recomp.57.cpp | 37182 | 8,  12,  80 | proyeccion: aspect = +8 / +12, escribe +40 del pase |
| sub_8249D5F8 | renut_recomp.59.cpp | 38235 | 8,  12,  16 | sin confirmar |
| sub_820D17F8 | renut_recomp.6.cpp | 588 | 16 | sin confirmar |
| sub_8249B9A8 | renut_recomp.6.cpp | 39311 | 44,  48,  52,  56 | sin confirmar |
| sub_82190270 | renut_recomp.60.cpp | 8094 | 0,  40 | sin confirmar |
| sub_82491800 | renut_recomp.60.cpp | 37550 | 4 | sin confirmar |
| sub_8249E2F8 | renut_recomp.8.cpp | 38526 | 84 | sin confirmar |
| sub_820C6498 | renut_recomp.9.cpp | 829 | 32 | sin confirmar |

Lectores de la estructura por ancho (+0) o aspect (+40), los que tocan la camara o la proyeccion:
sub_82190270, sub_82191200, sub_82491F20, sub_82492198, sub_82492320, sub_824986E0, sub_8218FB58, sub_82154968, sub_8215B778.

Pendiente: el codigo es PowerPC sin nombres. Hay que leer cada funcion y confirmar cual clampa la camara con el ancho
de la escena, y cual lo usa para el HUD o los fondos. La sonda s4_struct_probe registra esos valores en Splash Hill.
