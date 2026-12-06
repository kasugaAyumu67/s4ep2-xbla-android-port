# Progress log

Newest first.

## 2026-12-06: ultrawide con la lógica a 16:9 (sin compilar en el teléfono, sin prueba en el dispositivo)

Pedido: el ultrawide tiene que verse igual que 16:9 (misma escala vertical, misma HUD) con más escenario a los lados.
El ultrawide anterior movía la cámara y rompía niveles porque los mismos valores de ancho (+0 y +8 de la vista) alimentan
la proyección (que debe ser más ancha) y los límites de cámara y de carga (que deben seguir a 16:9). Otros ports de
juegos 2D lo resuelven igual: los límites del nivel se quedan en 16:9 y solo se ensancha la vista (Castlevania: Belmont's
Curse, DinoTale 32:9); Pokémon Legends Arceus (recomp) ensancha la proyección del juego y deja la HUD en su caja.

Cambios:
- app/src/s4/s4_struct_probe.cpp: los 8 lectores de la estructura de vista que no son la proyección ni el pase de render
  (sub_82190270, sub_82191200, sub_82491F20, sub_82492198, sub_82492320, sub_824986E0, sub_82154968, sub_8215B778)
  ven durante su llamada los valores de 16:9 (+0 = +8 = 1920, +40 = 16/9) si la vista es más ancha. Al salir se
  restauran los valores que escribió el juego (LogicWidthScope). La proyección (sub_82489E70) y el pase de render
  (sub_8218FB58) siguen con el ancho ultrawide.
- Cvar s4_ultrawide_logic_mask (entero, por defecto 0xFF): un bit por lector, para probar cada uno en el teléfono sin
  recompilar. 0 = ninguno (el comportamiento anterior).
- app/src/s4/s4_setup_probe.cpp: s4_ultrawide_auto ahora por defecto apagado. Solo se activa poniendo video_mode y
  s4_scene_width_override en sonic4.toml.

Probado: solo la lógica del envoltorio, en un programa aparte con memoria simulada (la vista ultrawide se ve como
1920 y 16/9 dentro de la llamada, y vuelve exacta al salir; con la máscara en 0 o con la vista en 16:9 no cambia nada).
No se compiló el juego: el entorno no tiene fmt ni el NDK de Android.

Pendiente, en orden:
1. Prueba en Splash Hill con s4_struct_probe = true y el toml nuevo; comprobar que la cámara no se desplaza al borde
   izquierdo al empezar el nivel (la franja negra del primer segundo del video anterior).
2. Si sigue, bajar la máscara por bits para encontrar el lector que causa el desplazamiento.
3. Fondos 2D: siguen a 16:9. Hay que ensancharlos (DinoTale lo hace con la reserva de tiles de fondo). No hecho.
4. Confirmar en el log que s4_ultrawide_logic_mask y los +0 de la vista se ven como se espera en cada lector.

Riesgo conocido: los hilos del juego leen la estructura sin bloqueo. Durante la llamada de un lector, otro hilo puede
ver los valores de 16:9. Si aparece un parpadeo o una cámara a saltos, es lo primero que revisar.

---

## 2026-12-06: lectores de la estructura de vista y sonda para Splash Hill (solo log)

Codigo generado (artefacto codegen-generated, subido por el usuario):
- sub_82488C98 es el unico sitio que lee el modo de video (XGetVideoMode). Todo lo demas sale de la estructura 0x824F1378.
- +0 y +8 (ancho de escena) vienen de una constante de 1920; +4 y +12 (alto) de 1080; +32 y +36 (1280 y 720) son
  constantes fijas del espacio 2D; +40 es el aspect 16:9 de la proyeccion.
- El viewport de 1280x720 (sub_821DAE18) usa constantes de la imagen, no la estructura.
- 46 sitios calculan la direccion de la estructura. La lista esta en docs/struct-readers.md.

Cambios:
- app/src/s4/s4_struct_probe.cpp (nuevo, solo log, cvar s4_struct_probe, apagado por defecto): registra las entradas
  (r3, f1 a f4) y la estructura (+0, +4, +8, +40) de sub_8218FB58 (pase de render), sub_82489E70 (proyeccion) y los
  lectores sub_82190270, sub_82191200, sub_82491F20, sub_82492198, sub_82492320, sub_824986E0, sub_82494268,
  sub_82154968 y sub_8215B778.
- app/CMakeLists.txt y app/CMakeLists-android.cmake: nuevo .cpp en la lista.
- docs/struct-readers.md (nuevo): el mapeo estatico de los 46 sitios.

Como probar: en sonic4.toml poner s4_struct_probe = true, jugar Splash Hill y buscar "[struct probe]" en el log.
Sin compilar ni probar en el telefono todavia.

Pendiente: leer cada lector para saber cual clampa la camara con el ancho de la escena.

---

## 2026-12-05: ultrawide automatico desde el modo de video (sin compilar, sin probar en el telefono)

Objetivo: ultrawide sin estirar y sin barras para cualquier pantalla, no solo 2772x1280.

Correccion de la entrada "ultrawide por defecto": en el codigo actual kAndroidBuiltInConfig NO trae video_mode, escena
ni aspect (solo el resto de la configuracion). Los cvars s4_scene_width_override y s4_aspect_override valen 0 por
defecto. Por eso los valores de la pantalla de prueba tienen que estar en sonic4.toml del telefono. No se anadieron al
built-in: forzarian 2772x1280 en todos los equipos.

Cambio (app/src/s4/s4_setup_probe.cpp):
- Nuevo cvar s4_ultrawide_auto (bool, por defecto true). Si el modo de video del invitado (video_mode_width x
  video_mode_height, solo cuando estan puestos en la configuracion) es mas ancho que 16:9, tras cada sub_82488C98 escribe
  la escena a altura 1080 y ancho 1080 x (ancho / alto), y el aspect de la proyeccion (+40, y +0 y +8 para el ancho) con
  el mismo valor. La imagen llena la pantalla sin estirarse.
- Sin video_mode configurado (1280x720 por defecto) o en 16:9 o mas estrecho: no cambia nada.
- Los overrides manuales (s4_scene_width_override, s4_aspect_override) siguen mandando si estan distintos de 0.
- Limite: aspect maximo 2.5 (pantallas 32:9 quedan con barras, el presentador las pone).

Comprobacion hecha: la formula da 2338.9 para 2772x1280, frente al 2339 y 2.165625 que se vieron bien en el telefono
(prueba en un programa aparte, no en el juego).

Como usarlo en otra pantalla: en sonic4.toml poner video_mode_width y video_mode_height con el tamano de la pantalla
en pixeles (por ejemplo 3440 y 1440). Ya no hacen falta los dos overrides. Si el config solo tiene window_width y
window_height, el cambio los usa (mismo orden que el kernel en xboxkrnl_video.cpp: video_mode_* y luego window_*).
Antes solo miraba video_mode_*, y con window_* en el config no se activaba nunca.

Pendiente:
- Detectar el tamano de la pantalla sola al arrancar (hoy hay que escribirlo en sonic4.toml).
- Fondos 2D: en la version de PC del juego (wsgf.org) los fondos se dibujan en 16:9 y se ven mal en ultrawide. Hay que
  revisarlo en el telefono con esta version.
- Probar: build por GitHub Actions, y en el log buscar "[setup probe] automatic ultrawide" y "scene width set".

Fuentes consultadas: wsgf.org (Sonic 4 Episode I, pagina de widescreen: Hor+ con el FOV, ultrawide con fondos en 16:9);
la nota de Xbox 360 en el foro de WSGF (EP1 corre de forma nativa a 1920x1080).

---

## 2026-12-05: codegen.yml sube el codigo generado como artefacto

Para el analisis del ultrawide: codegen.yml solo subia el log. Ahora sube app/generated y out/renut_image.bin como
artefacto "codegen-generated" (retencion 14 dias). Con el codigo generado se leen funciones con nombre y operaciones
de punto flotante legibles, en vez de desensamblar.

---

## 2026-12-05: el aspect de la proyeccion sale de +8 / +12

sub_82489E70 (renut_recomp.57.cpp) calcula el aspect de la vista como +8 / +12 (1920/1080 = 1.7778) y lo escribe en
una estructura del pase de render. Los overrides anteriores cambiaban +0 y +40, pero no +8: la proyeccion seguia en
16:9 dentro de una escena de 2339 px, y la imagen queda desplazada.

Cambio: s4_scene_width_override escribe +0 y +8 (los dos anchos). Con 2339 y 1080 el aspect queda en 2.1657, igual
al de la pantalla 2772x1280. Probar con el build nuevo: el log dice "+0 and +8 set to 2339".

---

## 2026-12-05: ultrawide por defecto y diagnostico apagado

Confirmado en el telefono (log ic4.log): con video_mode 2772x1280, s4_scene_width_override = 2339 y
s4_aspect_override = 2.16563, la imagen se ve bien (16:9 medido en pantalla, sin deformar, rendimiento normal:
~57 swaps/s en picos, sin frames >33 ms).

Cambios:
- app/src/android/s4_app_android.cpp: kAndroidBuiltInConfig trae los valores del ultrawide para esta pantalla
  (video_mode 2772x1280, scene 2339, aspect 2.165625). Otra pantalla necesita sus propios valores en sonic4.toml.
- Sondas apagadas por defecto: s4_viewport_probe, s4_setup_probe y s4_aspect_probe (los overrides siguen activos,
  no dependen de la sonda de log).
- app/renut_config.toml: elide_lr_stores = true (vuelve la elision de LR).

Pendiente: el ultrawide fijo a 2772x1280 no es general. Calcular el modo de video y el ancho de escena a partir
del tamano real de la pantalla.

---

## 2026-12-05: prueba del ancho de escena (+0) junto con el aspect (+40)

Resultado del experimento de solo +40 (s4_aspect_override = 2.333333): el override se aplico (+40 = 2.33333 tras la
llamada) y el juego corrio a ~60 fps sin cambio visible. El aspect de +40 no basta.

El volcado tambien mostro +0 = 1920 y +4 = 1080: la escena 3D. Vienen de constantes de la imagen: +0 de 0x8209425C
(1920.0) y +4 de 0x82094AE0 (1080.0). El renderer comun dice que Sonic 4 dibuja la imagen 3D a 1920x1080 y la
escala a la pantalla; las barras son el presentador metiendo 16:9 en una pantalla 2772x1280.

Nueva prueba: s4_scene_width_override (escribe +0). Para la pantalla 2772x1280:
  s4_scene_width_override = 2339
  s4_aspect_override = 2.165625
Con eso la imagen 3D seria 2339x1080 (aspect casi igual a la pantalla). Si se ensancha sin barras ni estirado, esa
es la palanca; si se rompe la escena o el HUD, +0 tambien lo usan otros lectores (27 funciones).

---

## 2026-12-05: experimento de aspect en la estructura global 0x824F1378

La sonda anterior volcaba r3 por error; la estructura que escribe sub_82488C98 es el global 0x824F1378 (r31 =
0x824F0000 + 4984): +32 = 1280, +36 = 720, +40 = 16/9. Lectores de +40: sub_8218FB58 (pase de render, llama dos veces
a sub_821DAE18), sub_8215B778, sub_82154968, sub_82190270.

Cambios en app/src/s4/s4_setup_probe.cpp:
- Vuelca 0x824F1378 (no r3), las 4 primeras llamadas y cada 600.
- Cvar s4_aspect_override (double, 0 = apagado): tras cada sub_82488C98 escribe ese ratio en +40. Prueba: 2.333333
  para 21:9. Si la imagen se ensancha sin estirarse, esa es la fuente. Si el HUD o la UI se rompen, otros lectores
  de +40 tambien dependen del 16:9 y hay que separarlos.

Como probar: en sonic4.toml, [Display] o la seccion del cvar, poner s4_aspect_override = 2.333333. Buscar en el log
"aspect override active". Tambien reiniciar la app para que tome el valor.

---

## 2026-12-05: sonda de la estructura de sub_82488C98 (solo log)

El codigo generado (artefacto codegen-generated) muestra que sub_82488C98 lee 16/9, 1/1280 y 1/720 de la tabla de
la imagen (base r30 = 0x820940C0, desplazamientos 2600/2604/2608), guarda 16/9 en +40 de la estructura que recibe en
r3 y escala x e y. Solo la llama sub_821644F8, que luego llama a sub_821DAE18. Esta sonda vuelca esa estructura
(floats, offsets 0 a 64) las 4 primeras veces y cada 600 llamadas; llama al original sin cambios.

- app/src/s4/s4_setup_probe.cpp (nuevo): hook de sub_82488C98, log "[setup probe]". Cvar s4_setup_probe, activo.
- app/CMakeLists.txt y app/CMakeLists-android.cmake: nuevo .cpp en la lista.

Lo que buscar en el log: un valor 1.77777 en +40 confirma que la estructura lleva el aspect; los valores de +44 y
+48 dan la escala del viewport. Si el 16/9 esta, el siguiente paso es cambiarlo por 21/9 y ver si la imagen se
ensancha sin estirarse.

---

## 2026-12-05: el codegen borraba ctx.lr (para la sonda de llamadores)

Primer log de s4_viewport_probe: ctx.lr vale 0 en todas las llamadas (una sola direccion "0x00000000", unas 600 llamadas
por segundo). Causa: app/renut_config.toml tiene elide_lr_stores = true (el "diet" de TFU-nx), que quita las escrituras
ctx.lr = <direccion de retorno> antes de cada bl. Para esta build de diagnostico se pone en false. Se vuelve a poner en
true cuando se sepa la lista de llamadores, porque la elision ahorra trabajo por frame.

Efecto secundario: con false el juego hace mas escrituras por frame y puede ir mas lento durante la sonda.
Tambien la sonda usa un mutex por llamada; si el rendimiento cae mucho, quitar el log por llamada.

---

## 2026-12-05: sonda de llamadores de sub_821DAE18 (solo log)

El analisis estatico de default.xex (sonic4.log de la sonda anterior y default.pe) muestra que sub_821DAE18 lee
1280, 720 y 1.0 de la imagen (0x8200076C..0x82000774) y los escribe en una estructura, con unos veinte llamadores.
No se identifico aun la matriz de proyeccion. Esta sonda registra en tiempo de ejecucion quien llama a esa funcion
(ctx.lr) y cuantas veces, y llama al original sin cambios.

- app/src/s4/s4_viewport_probe.cpp (nuevo): hook de sub_821DAE18. Log "[viewport probe]": un aviso por cada
  llamador nuevo y un resumen cada 600 llamadas. Cvar s4_viewport_probe, activo por defecto.
- app/CMakeLists.txt y app/CMakeLists-android.cmake: nuevo .cpp en la lista.

Prueba: build por GitHub Actions; buscar "[viewport probe]" en el log. Si aparece "ctx.lr is 0", el codegen no
guarda LR y habra que buscar otra forma de identificar al llamador.

---

## 2026-12-05: android-native.yml firma igual que android.yml

El APK de android-native.yml era debug: cada runner genera su propia clave de debug y el versionCode era 1, asi que
Android rechazaba instalarlo encima del anterior. Ahora compila assembleRelease con el keystore fijo (secreto
S4_KEYSTORE_B64) y versionCode = run_number, igual que android.yml. Hace falta que existan los secretos
S4_KEYSTORE_B64, S4_KEYSTORE_PASS, S4_KEY_ALIAS y S4_KEY_PASS. La app instalada en el telefono con firma de debug
hay que desinstalarla una vez (se pierden los datos guardados).

---

## 2026-12-05: sonda de constantes de aspecto (solo log)

Pedido: ultrawide sin estirar, sin barras negras y sin difuminar. Analisis de esta sesion:

- El presentador (sdk/src/ui/presenter.cpp) hace letterbox a 16:9 cuando la ventana es mas ancha (present_letterbox),
  y al escalar usa filtro bilineal (linea 1322). Con 1280x720 sobre una superficie 2772x1280 la escala no es entera:
  de ahi las barras negras y el desenfoque. Ninguna opcion del presentador lo quita sin recortar o estirar.
- La unica via sin barras ni desenfoque es que el juego dibuje a la resolucion del panel: proyeccion 3D mas ancha
  (Hor+) y modo de video del invitado a juego. Rayman lo hace parcheando sus constantes 16/9 en memoria
  (docs/NATIVE_RENDERER.md, widescreen), pero usa su propio renderer; no es copiable tal cual.
- Constantes conocidas en la imagen (0x82000000, 0x5D0000 bytes): 16/9 (0x3FE38E39), 9/16 (0x3F100000),
  1/1280 (0x3A4CCCCD), 1/720 (0x3AB60B61), 1280 (0x44A00000), 720 (0x44340000). No se sabe aun que codigo las lee.

Cambio (sin compilar, sin probar en el telefono; sin NDK en el entorno de trabajo):

- app/src/s4/s4_aspect_probe.cpp (nuevo): una vez, en el primer paso del hilo de frames, busca esos patrones en la
  imagen y registra sus direcciones ("[aspect probe]"). Cvar s4_aspect_probe, activo por defecto. No cambia valores.
- app/src/s4/s4_speed_diag.cpp: una llamada al inicio del hook de sub_82488958.
- app/CMakeLists.txt y app/CMakeLists-android.cmake: nuevo .cpp en la lista.

Prueba: build por GitHub Actions; en el log buscar "[aspect probe]". Lo que se necesita del resultado: las direcciones
de 16/9 y de 1280/720 y cuantos aciertos hay. Con eso se busca en default.xex que codigo las carga (proyeccion y
layout 2D). Solo despues se decide el parche; no antes.

---

## 2026-12-04 (noche 2): audio confirmado, X e Y al tamano de BACK/MENU, ultrawide pendiente

- Audio: el usuario confirma que el pacer funciona "super bien" en el telefono.
- Botones X e Y: radio 0,047 h (igual que BACK y MENU), a 0,185 h del salto (sin tocarse; 17-20 px de separacion).
  Mismo tratamiento que BACK/MENU: anillo `action_ring`, amarillo al pulsar, etiqueta en el modo con arte. En el modo
  plano (sin arte) BACK y MENU tampoco tienen etiqueta, asi que X e Y se quedan igual.
- Ultrawide sin estirar: NO hecho. El presentador ya hace letterbox a 16:9 (`present_letterbox`), no estira. Para ver
  mas escena hace falta que el juego enmarque mas ancho: cambiar la proyeccion 16:9 que calcula el juego (en Rayman son
  las constantes 16/9 y 9/16 de UbiArt, en 0x8201EF58 y 0x8201EF5C). En S4 esas constantes estan en `default.xex` o en
  `app/generated`, que no estan en el repo. Hace falta buscarlas en el juego y comprobar el modo de video del invitado
  (`video_mode_width` ya existe, 1280 por defecto).

---

## 2026-12-04 (tarde): orientacion horizontal fija y botones X e Y

Pedido: solo horizontal, y botones X e Y al lado del salto.

- **Orientacion.** El manifiesto ya tenia `sensorLandscape`, pero SDL3 decide la orientacion al crear la ventana: sin
  `SDL_HINT_ORIENTATIONS`, una ventana redimensionable pide `SCREEN_ORIENTATION_FULL_USER`, que permite vertical
  (`sdk/thirdparty/sdl3/android-project/.../SDLActivity.java`, `setOrientationBis`). Cambio: el hint
  `"LandscapeLeft LandscapeRight"` en `app/src/android/s4_entry_android.cpp`, junto al hint de sondeo. Sigue permitido
  el giro entre los dos sentidos horizontales. Para uno solo: `android:screenOrientation="landscape"` en el manifiesto.
- **X e Y.** En `app/src/android/s4_touch_pad.cpp`: X (`SDL_GAMEPAD_BUTTON_WEST`) a la izquierda del salto, Y
  (`SDL_GAMEPAD_BUTTON_NORTH`) encima. Radio 0,085 h, separacion 0,22 h desde el centro del salto. Zona de toque, dibujo
  (anillo, amarillo al pulsar) y etiqueta. Geometria comprobada en 2772x1280, 2400x1080 y 2340x1080: sin solapes, a
  14-17 px del boton A, dentro de la pantalla.
- **Pendiente:** no compilado (faltan las cabeceras de ImGui y el NDK en esta maquina). Probar en el telefono: que no
  gire a vertical y que X e Y envien botones (linea `[pad] botones 0x...` en el log).

---

## 2026-12-04 (noche): reloj de audio (pacer) por defecto, scanner de shaders, A/B en host

Pedido: portar lo util de los repos NFSMW y Carbon 360, y el audio.

**Audio. Cambio: `audio_android_pace` (AAudio), activo por defecto.** Un hilo del driver libera los permisos del
productor a 5,33 ms por bloque, con reloj monotonico, en vez de liberarlos en `Pull()` (los pulls del dispositivo).
La regla viene de `libs/audio/audio_pace.h` de ps3recomp (MIT, copia en `app/src/android/s4_audio_pace.h`, con
atribucion). La cola del dispositivo solo guarda la deriva: se salta un periodo sobre HI (6 bloques), se reinicia
bajo LO. `TopUpPermits` no libera mientras el pacer este activo. Rollback: `audio_android_pace = false`.

**Correccion del mismo dia:** la primera version tenia HI 6 y LO 2 (valores PS3, unos 32 ms de colchon). Con los huecos del dispositivo de 40 a 64 ms del log, eso vaciaria la cola y se oiria silencio. Ahora HI 20 (salto por encima, antiguo target, unos 107 ms) y LO 12 (reinicio por debajo; el colchon se asienta cerca de LO, unos 64 ms). Medido en A/B: LO 2 -> cola 4 y 3 pares; LO 8 -> cola 8 y 8 pares; LO 12 -> cola 12 y 12 pares de 575 bloques; el camino antiguo -> cola 20 y 300 pares de 582. El compromiso es colchon contra pares: mas LO da mas colchon y mas pares, pero con LO = HI los pares volverian (cada pulso de 2 bloques dispararia 2 permisos seguidos).

Pruebas en host (sin dispositivo):
- `tests/audio/test_pace.cpp` (tiempo real, 3 s): dispositivo que pulla 1 bloque por periodo, y uno que pulla 2 bloques
  cada dos periodos. Pacer apagado con pares: 300 de 582 bloques llegan en pares (52 %), cola max 20. Pacer encendido:
  3 pares de 566, cola max 4. Cadencia 566 bloques en 3 s (esperado ~562).
- `tests/audio/test.cpp` (determinista, top-up por pulls): sigue pasando; fijado a `audio_android_pace = false`.
- ASan limpio en `test_pace`.
Limitacion: el dispositivo es un modelo sintetico. Falta la prueba en el telefono: ver `[aaudio pace] 10 s` en el log
(blocks released, skipped, restarts, queue max).

**Shaders. Correccion de la propuesta anterior:** la mejora de constantes por UBO de NFSMW (`RawBufferLoad`) es de su
renderizador nativo en HLSL. La ruta Xenos de S4 (SDK, SPIR-V de Xenia) ya usa UBOs para constantes
(`kConstantBufferSystem`, `kConstantBufferFloat*`, `command_processor.cpp`). No aplica, no se porta.

**Pantalla de compilacion en primera ejecucion (NFSMW).** Bloqueada por un dato que no tengo: si `SHADER.AMB` trae
microcodigo o HLSL. `tools/scan_s4_shaders.py` lo responde sobre tu copia del juego (solo lectura):
`python3 tools/scan_s4_shaders.py "<carpeta del juego>"`. Si da microcodigo y nada de HLSL, se puede hacer la pantalla
que enumere todos los shaders; si da HLSL, solo se cachean los vistos en juego. Probado con un archivo sintetico.

**Carbon 360.** Sus dos arreglos de CPU ya estan en el port (`vulkan_dynamic_rendering = false`, lectura de
`/proc/self/maps` sin repetir). El renderizador nativo es demasiado grande para este paso.

Archivos: `app/src/android/s4_aaudio_driver.{h,cpp}`, `app/src/android/s4_audio_pace.h` (nuevo),
`tests/audio/{test.cpp,test_pace.cpp,stubs/rex/thread.h}`, `tools/scan_s4_shaders.py` (nuevo).

---


## 2026-12-04 (audio permit accounting rebased on the 2026-12-04 tree; corrections to the earlier analysis)

Base: the XBLA tree that came in after the last entry (its own 2026-12-04 entry, v2 with queue margin and pacer alternate
off by default). It still had the permit bug: initial_permits never set, consumed_frames_ never incremented, and the
top-up released its consumed term on top of the deficit.

Evidence, harness (tests/audio, the command in RUN.txt), before the change: max queue 23 blocks, target 20, FAIL.
After the change: max queue 20, min queue after recovery 17, ALL CHECKS PASSED. Target off (0): no stall, queue
stays at the semaphore maximum after a gap (original design of that mode, not fixed, not the default).

What the bug does, corrected. Steady state of the old rule, with queued Q, outstanding O and S = Q + O: each block the
device takes lowers S by one, and the old rule then releases one more, so S settles at target + 1 (not unbounded). With
the 3-block prefill counted as zero, the driver's view is off by 3 more: target + 4 in total. The harness shows target
+ 3 (23 against 20), which is the same effect. So the bug explains a queue about 3 to 4 blocks (about 20 ms) above the
target. It does NOT explain the 41 to 51 blocks on the 2026-12-03 device log. An earlier note in this session said the
queue "fills to the semaphore maximum" from the same double count: that was wrong, and it is withdrawn. The 41 to 51
blocks remain unexplained and need a device log with the new counters.

Changes on this base (app/src/android/s4_aaudio_driver.{h,cpp}, plus the SDK and test files of the same change):
- permits_outstanding_ starts at initial_permits() (AudioSystem releases the prefill and passes it on).
- consumed_frames_ is incremented in Pull and used only when audio_target_depth is 0.
- TopUpPermits: with the target on, the deficit only; with it off, one permit per block played.
- The 10 s line now says "permits released by the top-up" (it was "permits beyond one per block").
- tests/audio/stubs: AAudioStream_getFramesPerBurst, setBufferSizeInFrames, getXRunCount declared (the new driver uses
  them). test.cpp defines them for the harness.
- SDK: audio_driver.{h,cpp}, audio_system.{h,cpp}, sdl_audio_driver.cpp (same rule as AAudio).

Checked, not proven: the SDK audio files and the AAudio driver pass a syntax check against the real SDK headers (C++23,
g++ 13). No full build (NDK, CMake, codegen). Nothing on a phone.

Not changed in this entry: the queue margin and pacer-alternate experiments (left off, as in v2).

Next: the 41 to 51 block queue needs a device log with the counters of this build; then decide on the margin.

## 2026-12-04 (second log, user report: game at 5 to 11 fps): both changes OFF by default

Log sonic4.log (238 lines, after the 00:59 changes): pacer steps 285 to 305 per 10 s (before: 670 to 775), guest swaps 7 to 11
a second, frame interval mean 32 to 36 ms. The audio worker reported "waited 9000 ms for room" per 10 s, that is inside the
guest's audio callback, so the audio side back-pressure stalled the guest frame: the cause of the drop is the audio change.
Queue was still 0 to 52 blocks, so the cap did not hold either. The hold change (woke 41 to 53, held 40 to 54) also halved the
steps; not separated from the audio change in this log.

Now: audio_android_queue_margin default 0 (off); s4_android_pacer_hold_alternate default false (the original hold rule
again); the new rule stays available behind its cvar. Next test: one log with the defaults (should return to about 600 to 700
steps and 55 to 60 swaps), then the audio cap alone with margin 4 and the hold alone with alternate on, one at a time.

## 2026-12-04 (fles: build of 2026-12-03 20:11, video, log): audio queue back-pressure and the Present hold: changes made, NOT built or run

Evidence (fles.zip: sonic4.log, one first-start session, and "rendimiento y audio del port.mp4", 17 s, 1248x576):
- Audio queue: "queue 41-51 blocks" in every 10 s window against audio_target_depth 20 (about 107 ms). The device gaps are
  fine (longest 63 to 125 ms, no XRuns, 0 silence in 9 of 10 windows), so the cost is latency: 41 to 51 blocks plus the
  85 ms device buffer is roughly 300 ms between the game's sound and the picture. The producer makes 187.5 frames a
  second, which is the device rate, so the queue never drains to its target.
- Present hold: in the later windows the frame thread was woken 33 to 66 times per 10 s while 315 to 405 Presents were
  held back, and guest swaps fell from 60 a second (first window, woke 198) to 32 to 48. The old rule held a Present
  whenever one step had happened since the previous one; after one hold that was nearly always true, so the hold locked.
- Video: the overlay reads 38 to 55 fps; two freezes of 164 ms (7.9 s) and 124 ms (16.1 s). The audio has no clipping
  (peak -2.9 dB) and no silence after the first 0.6 s.
- Pipelines: 102 "Creating graphics pipeline state" lines in the first two minutes, on a first start (no cache yet).
  The shader header bug of 2026-12-03 is not in this log's second start (only one session), so the prewarm is untested.
- Driver: Mali-G925-Immortalis MC11, driver r49p1 (the erratum range of Arm 3786926); dynamic rendering is off on Android
  (vulkan_dynamic_rendering = false), so the erratum path is not used.

Changes:
- `app/src/android/s4_aaudio_driver.cpp`, `.h`: SubmitFrame waits (sleep 0.5 ms, at most 30 ms per block) while the queue
  holds audio_target_depth + audio_android_queue_margin blocks, and only while the device pulled in the last 50 ms (so a
  stopped device never stalls the game's audio). Cvar audio_android_queue_margin, default 4; 0 = the old behaviour. The
  10 s line now prints the target, the margin and "the game's worker waited N ms for room". The permit accounting is
  unchanged: the top-up cannot be verified without the semaphore's maximum-count behaviour (Release fails above it), so
  the queue is capped at the producer instead of by the permits.
- `app/src/s4/s4_speed_diag.cpp`: the Present hold never holds two Presents in a row (g_hold_last_held). s4_android_pacer_hold
  still switches it off.

Expected in the next log: queue about 20 to 24 blocks in the 10 s line (not 41 to 51), "waited N ms for room" non-zero, no
new silence and no XRun increase (the 63 to 125 ms gaps must stay inside a 107 ms queue). For the hold: "woke" should be
close to half the Presents, and guest swaps should rise toward 60 a second. If swaps do not rise, set s4_android_pacer_hold
= false and compare. The freezes: check whether they fall on the pipeline-creation lines of the first start.

Not verified: nothing compiled (no Android NDK here); the isolated syntax check passes only for the new expressions.

## 2026-12-03 (ShiftGlue SDK review: pacer deadlines, guest frame sequence): changes made, NOT built or run

Asked: review the ShiftGlue SDK (fork of ReXGlue with an Android arm64 target), apply what helps this port, deliver a zip.
Nothing here was compiled (no Android NDK in the work environment).

Reviewed and already here or not applicable:
- Shader storage: ShiftGlue seeks to the start before the `.xsh` header read (pipeline_cache.cpp, InitializeShaderStorage).
  This confirms the fix made earlier today in this repo, which also flushes the rewritten header (ShiftGlue does not).
- Mali clear values (pinyon-shift #1101, #1107): the swapchain render pass is fine here (pClearValues is set when the load
  op is CLEAR). The intermediate guest-output pass uses DONT_CARE, so a null pClearValues is correct there.
- Swapchain shrink on Android (`android_present_divisor`): its rule never goes below the guest output's 720 short side,
  so with the 1280x720 output on a 2772x1280 window it divides by 1. Not applied.
- Mali experimental flags (vertexPipelineStoresAndAtomics, geometry shader, fillModeNonSolid): same defaults here, and
  vertex memory export is already skipped on this device (see the 2026-12-03 log).
- Adreno tooling (adrenotools, Turnip, GPU turbo): Adreno only, not used on the Mali-G925.
- SDL audio at 10 ms callbacks (SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES 480): not applied. The log shows 63 ms gaps between
  AAudio callbacks; with a 10 ms stream those become dropouts. Our AAudio driver already opens stereo.
- db16cyc yield: still rejected, as in the entry above (no gain measured).
- Latency-critical thread placement: off on Android in ShiftGlue too (measured there), consistent with our handling.
- Specialized pipeline descriptions (the `.signs.xpso` file): not ported, needs shader specialization we do not have.
- Event-driven waits (posix_event_driven_waits): already the default here.

Changes:
- `sdk/include/rex/ui/presentation_pacer.h` (new, from ShiftGlue, unchanged): PresentationDeadlineScheduler. The next
  deadline is the previous one plus the period, so the cap does not drift.
- `app/src/s4/s4_speed_diag.cpp`: with `s4_pacer_cap` on, the cap now uses that scheduler on a 60 Hz grid by default
  (cvar `s4_pacer_cap_fixed_grid`, true). Off restores the 2026-12-02 rule. Both sleeps now use a precise tail (sleep,
  then the last 500 us spun). The cap itself stays off by default, as before. Why it matters: the 2026-12-02 entry measured
  the old rule holding 97 percent of steps and swaps falling from 60 to 45 a second. The fixed grid is the candidate to
  test first: expected swaps near 60 and step count near 600 per 10 s if the game's frame fits 16.67 ms.
- `sdk/include/rex/ui/presenter.h`, `sdk/src/ui/presenter.cpp`: `guest_output_refresh_sequence_` counts each real guest
  frame published to the mailbox, and `GuestOutputRefreshSequence()` reads it.
- `sdk/src/ui/vulkan/vulkan_presenter.cpp`: the "guest output in the 600 paints" line counts new or repeated frames by
  that sequence, not by the image pointer. The earlier count was unreliable (see the entry above). Repaints are not
  skipped: the touch-pad overlay is drawn by the presenter, so a skip could freeze it. Measurement only.
- `THIRD_PARTY_NOTICES.md`: ShiftGlue row (BSD-3-Clause).

Expected next-log lines: `[presenter] guest output in the 600 paints: N new, M repeated` with N now exact; `[s4 cap]`
lines with held steps when `s4_pacer_cap = true`.

## 2026-12-03 (second pass: shader storage reset, ring wait, display rate, audio telemetry): changes made, NOT built or run

Asked: do everything possible for audio and fps, and deliver the changes as a zip. Nothing here was compiled (no Android
NDK in the work environment). Every change is behind a cvar or is a clear bug fix; check each line in the next log.

Evidence used (sonic4ep1.log, 2026-12-03, five sessions):
- `S4 shader storage 58410A07: no valid header` in all five sessions, so the shader file is emptied at every start and
  62 to 92 shaders are translated again. Pipeline descriptions do persist (0, 63, 127, 229, 312 on disk), so the file
  that reads its header from the start works and the shader one does not.
- The pipeline description file seeks to the start before reading its header (`Seek(..., SEEK_SET)`). The shader file
  does not, and it is opened "a+b". Our reading: the header read fails when the position is not at the start, and the
  branch that truncates the file runs. Not yet confirmed on the device.
- `[aaudio] 10 s`: zero silence and zero underruns in every window, but callback gaps of about 63 ms and device waits of
  up to 460 ms. The AAudio buffer is the device default (4104 frames, about 85 ms) and the ring keeps about 30 ms queued.
  A shorter AAudio buffer would turn a 63 ms gap into an audible dropout, so the buffer change stays off.
- `[bottleneck]`: about 695 pacer steps per 10 s against 600 at 60 Hz, guest work 0.5 to 1.5 ms per step. The Android
  hold is active (about 350 presents held back per 10 s) and does not bring the step count down.
- Correction: the "repeated paints" counter compares the mailbox image pointer, not the picture (see the entry above),
  so the 21 % repeats in the earlier analysis are not evidence. The display-rate change below does not depend on it.

Changes:
- `sdk/src/graphics/vulkan/pipeline_cache.cpp`: read the shader file header from the start (seek first), log the bytes on
  disk before the check, and flush the header when it is rewritten. Expected next-log line: `header valid` on the second
  start, and "shader modifications to translate" falling toward zero.
- `sdk/src/graphics/command_processor.cpp`: cvar `gpu_ring_wait_sleep_first` (Android default on). The ring thread
  sleeps on its wakeup event from the first empty poll, as the Switch path already does, instead of polling 500 times
  with yields. Off restores the old spin. Check CPU per thread with and without it.
- `sdk/src/ui/vulkan/vulkan_presenter.cpp`:
  - cvar `vulkan_android_display_rate` (Android default 60): ANativeWindow_setFrameRate, fixed source, loaded with dlsym
    (minSdk is 29). 0 = the phone's choice. Expected line: `[display] refresh requested: 60 Hz, fixed source; result 0`.
  - cvar `vulkan_android_prefer_fifo` (default off): FIFO with at least three images instead of MAILBOX. A/B test only.
  - log line `[present] surface current transform ...`. A current transform other than identity means the compositor
    rotates every frame; the pre-rotation fix from XDroid (see its PATCHES.md) would then be needed.
- `app/src/android/s4_aaudio_driver.cpp`:
  - the existing `[aaudio] 10 s` line now ends with the XRun count the system keeps for the stream.
  - `[aaudio] burst N frames` log line.
  - cvar `audio_android_buffer_bursts` (default 0 = unchanged). 2 = Google's double buffer. Try only after the ring wait
    change shows the callback gaps falling.

Not done: a Performance Hint session covering the ring and audio threads (needs thread ids registered from the SDK),
and a FIFO test with the display rate at 120 Hz. Hint and ring-thread changes need one device run each to judge.

## 2026-12-03 (optimisation review, fork search, bounded swapchain acquire): one change, NOT run on a device

Asked: optimise the Android port (fps, performance, broken audio), search the ReXGlue ports and forks for fixes, review
the original NX tree, pick the best path and apply one real change.

Reviewed:
- Original NX tree (S4ep1-nx-main): the pacer fix (`s4_pacer_fix`, draw.cpp, sub_8249E2F8). The Android hold
  (`s4_android_pacer_hold`, s4_speed_diag.cpp) is the same rule: a Present after a deadline step does not wake the frame
  thread. The Android version clears the frame slot for the whole original Present body, where NX only skips the wake
  tail. Same effect as far as the code shows; it is not a bug. Still unmeasured.
- Forks and ports (web search, 2026-12-03):
  - ShiftGlue / CrownPark (pinyon-shift issue 601): adopted there, and not yet checked for Sonic 4: the host-thread FP
    mask fix (latent FP traps on guest GPU callbacks) and the vpkuhus aliasing fix (PowerPC codegen, correctness).
    Rejected there: the db16cyc yield (no gain measured) and the fetch-constant memoisation (no hits).
  - mcla-recomp issue 48 (summarised from ShiftGlue, FH1 and SpeedBreaker): the bounded swapchain acquire (done here),
    frames in flight (already 3 in this port: kMaxFramesInFlight), pipeline description cache (open upstream, not ported).
  - Earlier notes still apply: NFSMW Recompiled Mobile, rexglue-android-android, XenosRecomp (see the memory notes).
- Presenter repeat counter: "repeated" compares the guest mailbox image pointer, not the frame content. If the slot
  is reused, a new frame counts as a repeat. So the 63 % repeat figure of 2026-12-02 is not reliable, and skipping
  presents by that test could freeze the picture. No change based on it.

Change (only one):
- `sdk/src/ui/vulkan/vulkan_presenter.cpp`: the swapchain acquire waited with UINT64_MAX on every platform. New cvar
  `vulkan_acquire_timeout_ms` (Android 50 ms, other platforms 0 = old behaviour). Only the semaphore path is bounded.
  On VK_TIMEOUT or VK_NOT_READY the paint returns kNotPresented, logs one line per 60 skips, and the next tick retries.
  The guest mailbox is not consumed before the acquire, so no frame is lost.
- Why bounded: a surface that stops handing back images would block the UI thread forever. This is a stall guard,
  not a speed-up. It does not explain the 6 to 19 ms acquire times in the 2026-12-01 log.

Checks done:
- `g++ -std=c++23 -fsyntax-only` on the original and the modified vulkan_presenter.cpp, with the SDK and thirdparty
  headers and stubs for renderdoc, wayland and xcb (no NDK here). Both give the same two errors, from the renderdoc
  stub, and no error inside vulkan_presenter.cpp. So the new code parses and type-checks against the real headers.

Not checked: the build with the NDK, and the device. Next device log should show, in addition to the existing lines,
any "no swapchain image within 50 ms" line. If it appears often, the acquire is waiting on the display, not on a hang,
and the cvar should be raised or set back to 0.

What did NOT change, and why: the FPS limit itself. The 2026-12-03 log shows 39 to 48 guest swaps a second and a pacer
wait of 12 to 13 ms a frame, so the frame thread waits on the presentation side. That points at the render path, but
the one cause is not yet shown by a measurement. Phase 1 of docs/performance-plan.md (per-frame guest CPU time, frame
histogram) is still the step that decides it.

## 2026-12-03 (user report: audio worse after v4): cushion restored to 20 blocks

Report: after v4 the audio sounds worse (choppy, slow), and the visible result did not change.

Correction of v4. The "queue overshoot" fix trimmed the queue from 17 to 27 blocks down to 12. The 2026-12-03 log of v4
(before that fix) showed 0 % silence with the queue at 17 to 27 blocks, so the larger queue was absorbing the 64 ms
callback gaps. At 12 blocks (about 64 ms) the cushion is the same length as the gap, so any gap a little longer is heard
as a cut. The v4 fix was right in its accounting (the prefill was counted twice in the other direction), but the target
of 12 was the wrong number.

Change:
- `audio_target_depth` on Android: 12 -> 20 blocks (about 107 ms ahead of the device).
- `audio_maxqframes` on Android: 16 -> 32 (the semaphore maximum; BioShock 1 Android also uses 32).
- The prefill accounting from v4 stays. With target 20 the harness shows the queue at 17 to 20 blocks and never above
  the target. No overshoot.

Cost: the sound is about 107 ms behind the picture, against about 64 ms before this change. This is the trade-off: fewer
cuts, more delay. The cvar is the knob: set audio_target_depth in sonic4.toml to find the lowest value without cuts.

Not claimed: this is not measured on a phone. The check is the next log: silence % per 10 s and the gaps over 20 ms
(new in v5). If silence stays at 0 % and the cuts are gone, the cushion was the cause. If the sound is still slow, the
"got X Hz" line in the start log is the next thing to read (v5 diagnostics).

## 2026-12-03 (user report after v4: audio still slow and choppy): diagnostics only, no fix yet

Report: "el audio se sigue escuchando mal, lento y entrecortado" after v4 (queue overshoot fixed in the harness).

What the logs so far do NOT explain:
- Choppy: the device buffer is 4104 frames (about 85 ms) in performance mode normal. A callback gap of 64 ms is shorter
  than that buffer, so by itself it should not be heard as a cut. The gap may not be the cause of the choppiness.
- Slow: the log printed "stream started: 48000 Hz", which is what the driver asked for, not what the device gave. If the
  device runs at another rate, the sound plays at the wrong speed. This was never read from the stream.

Added in this entry (diagnostics, no behaviour change):
- At start: `AAudioStream_getSampleRate` and `AAudioStream_getChannelCount` are logged as "asked ... got ...". If the
  rate or channels differ from 48 kHz and 2 channels, a warning line says so.
- Each 10 s window: `gaps over 20 ms` and `gaps over 40 ms` count the callback gaps. A count of many long gaps means the
  choppiness is frequent. A count of few means it is rare, and the cause is somewhere else.

Not added on purpose: AAudioStream_getXRunCount. Its exact signature is not in any header available here (the NDK is
not in this container), and a wrong signature breaks the CI build, as the X_STATUS error did.

Next, depending on the new log:
- If "got" differs from 48000: the slow sound is a rate mismatch. Fix the sample rate in the driver.
- If gaps over 20 ms are many per 10 s: find the thread that stalls every ~64 ms.
- If gaps are few and the sound is still choppy: the audio data is wrong (mixing, XMA decode, the fold). Compare with
  the SDL driver: set s4_android_aaudio = false and listen to the same scene.

## 2026-12-03 (log files_1, build 0.1.0-paso1 with AAudio on): audio queue overshoot fixed

Log: sonic4.log, 08:05 to 08:07, 6 windows of 10 s, AAudio on (`[aaudio] stream started: 48000 Hz, 2 ch float, device
buffer 4104 frames, performance normal`, callback thread at nice -16).

Measured:
- Audio silence: 0 % in every window after start (0.9 % in the first window only).
- Producer: 187 to 189 frames a second (187.5 needed); busy about 2.5 %.
- Device callbacks: gap between callbacks 63.5 to 64.1 ms in every window after start (140.7 ms in the first). The
  same 64 ms median was in the 2026-12-02 log, before AAudio. So the device-side gap is not caused by the driver. Next
  step: find what runs every ~64 ms (the callback thread, GC, a lock held by another thread).
- Queue: 17 to 27 blocks (90 to 145 ms). The target was 12 blocks.
- Paints: about 59 a second (the 60 Hz cap works; was 120). Repeats: 5 to 29 %.
- New game frames: median 48 a second (the 2026-12-02 median was 39). Game logic: 0.9 ms of work per step, about 67
  steps a second (frame cap off). So the limit is the render path, not the game logic.
- Presenter acquire and present: 2.7 to 6.9 % of the time (was 5 to 56 %).

Cause of the queue overshoot: `permits_outstanding_` started at 0, but the audio system gives the semaphore
`audio_android_prefill` permits (3 on Android) at start, and SubmitFrame uses them without this driver counting them. The
counter went to -3 for the whole session, so the top-up released 3 blocks too many and the queue sat at target + 3. The
simulation shows the same: with target 12 the queue reached 15, and with target 6 it reached 9. The log's 17 to 27 is
larger than +3, and this entry does not explain the rest.

Fix: `Initialize()` sets `permits_outstanding_` to the prefill (`audio_android_prefill`, read through REXCVAR_GET).
Harness, same scenario: before the fix the queue reached 15 (target 12); after the fix it reaches 12. The check that the
queue never passes target + 1 fails before and passes after. Real-header syntax check of s4_aaudio_driver.cpp passes.

Not resolved in this entry:
- The "permits beyond one per block" counter in the `[aaudio] 10 s` line reads about 1 per callback, which does not
  match a flat queue. Its definition needs review before it is used to judge the top-up.
- The 64 ms device gap: see above.
- The 50 % draw-resolution test (see the web search note): the render path is the limit, so this is the next A/B.

## 2026-12-03 (CI build fix): the android-native run failed on the audio driver header; fixed

GitHub Actions run 47022349940 (android-native, job "Falló la compilación del juego para arm64") stopped at
`CMakeFiles/renut.dir/src/android/s4_app_android.cpp.o`: `app/src/android/s4_aaudio_driver.h:113: unknown type name
'X_STATUS'; did you mean 'rex::X_STATUS'?`. Every other changed file had compiled in that run (memory_posix.cpp,
presenter.cpp, audio_system.cpp, sdl_audio_driver.cpp). The test harness had hidden the error because its stub put
X_STATUS in the global namespace.

Fix:
- `s4_aaudio_driver.h` and `.cpp`: `rex::X_STATUS` in the signature of `CreateDriver`.
- `s4_aaudio_driver.cpp`: the SDK macros `X_STATUS_SUCCESS` and `X_STATUS_UNSUCCESSFUL` expand to an unqualified
  `X_STATUS`, which is not visible in `s4::audio`. Replaced with `rex::X_STATUS(0)` and `rex::X_STATUS(0xC0000001u)`.
- The harness stub now declares X_STATUS in namespace rex, as the SDK does.

Verified this time against the real SDK headers, not only the stubs: `g++ -std=c++23 -fsyntax-only` on
`s4_aaudio_driver.cpp` passes with the SDK include paths and thirdparty includes; only the NDK header
`aaudio/AAudio.h` is stubbed. `s4_app_android.cpp` cannot be checked here (it needs the generated
`generated/renut_init.h` from the build).

Also checked: the SDL main loop uses SDL_WaitEvent (windowed_app_context_sdl.cpp), not a polling loop, so
SDL_POLL_SENTINEL from Rayman Origins does not apply to this port. The note in the 2026-12-03 second-pass entry that
it "needs a touch wakeup" is superseded.

## 2026-12-03 (second pass): baseline from the 2026-12-02 log, memory commit, audio depth; NOT built or run

Correction. The first entry of this day quoted "about 12 % silence" and "queue 0 to 8" as the old numbers. Those came
from an older device log quoted in a code comment, not from the 2026-12-02 log. Measured over 227 windows of 10 s (46
minutes, build 0.1.0-paso1, SDL audio):
- Game-side silence (missing game frames): 0.00 % of frames; median 0 per window.
- Device callbacks: about 234 gaps over 20 ms and about 132 over 40 ms per 10 s; longest gap between callbacks
  median 64 ms, 133 ms in the first window, 684 ms once. The device asks for 16 to 20 ms per callback.
- Game queue (SDL): median 5 frames, minimum 0 only in the first window.
- Producer: 170 to 188 frames a second (187.5 needed), busy about 2 %, waiting for the device.
- Presenter: 120 paints a second, 63 % of them repeats of the same guest frame.
- Guest swaps: median 39 a second (range 22 to 60). Pacer step work 0.4 to 1.4 ms; the pacer wait is 12 to 13 ms.
So the sound gaps are on the device side. The game-side silence counter does not see them. The game producer is not
short of work, and the mutex in the old SDL callback is not what the log shows as the limit.

Changes in this pass:
- `sdk/src/core/memory_posix.cpp`: a commit on an existing reservation (EEXIST path) calls mprotect first. It no longer
  reads and parses /proc/self/maps on every commit. Rayman Origins Recomp measured stalls at the world map and at level
  changes from exactly this path (its Android fix 2). Our code had the same path.
- `app/src/android/s4_aaudio_driver.cpp`: AAudio callbacks of 256 frames (one game block per callback), usage
  AAUDIO_USAGE_GAME and content type music (Android docs: games should declare their usage so the system routes and
  sizes the stream for a game). BioShock 1 Android uses 256-frame callback alignment too.
- `sdk/src/audio/sdl/sdl_audio_driver.cpp` (`audio_target_depth`) and `sdk/src/audio/audio_system.cpp`
  (`audio_maxqframes`): on Android the queue ahead is 12 blocks (about 64 ms, was 6 = 32 ms) and the semaphore
  maximum is 16 (was 8). Aim: absorb device gaps of about 64 ms. Cost: about 32 ms more delay on the sound. A device
  gap of 133 ms still empties the queue. Both are cvars, so the old values are one line each in sonic4.toml.
- The UI paint cap (`ui_paint_min_interval_us` 16667) from the first pass is unchanged.

Not changed, and why:
- `sustainedPerformanceMode` (GameActivity.java): BioShock 1 Android removed it, saying it throttled clocks. Liberty
  Recomp kept the same option and says it helps steadiness. There is no A/B on this device yet, so it stays on.
- SDL_POLL_SENTINEL=0 (Rayman Origins Recomp, fix 4): the touch overlay needs a wakeup event first, or touch input waits
  for the next SDL event. Not done without that change.
- Presenting in the background (Rayman Origins Recomp, fix 5): needs a hook in the guest's Present path on Vulkan. Not
  done.

Not checked: none of this is compiled with the NDK or run on a device. The audio driver is checked by the harness in
tests/audio (see its RUN.txt). The memory change is a 6-line edit in a file that needs the full SDK to compile.

## 2026-12-03 (audio on AAudio, UI paint cap 60 Hz): code changed, NOT built or run on a device

Asked: fix the broken and slow audio, raise FPS and performance on Android, and reuse what helps from the other
recompiled ports sent in the same session (NFSMW Recompiled Mobile, Rayman Origins, The Simpsons Game, Earthworm Jim HD).

What the code shows (read from the source, not measured on a phone):
- The SDL audio driver takes `frames_mutex_` in its device callback and does the frame conversion inside that lock.
  The game's audio worker takes the same mutex in `SubmitFrame`. Each time the game holds it, the device callback
  waits, which is a gap in the sound. NFSMW Recompiled Mobile's AAudio driver names this as the classic cause of cuts.
- The UI thread on Android paints at most every 8 ms (`ui_paint_min_interval_us = 8000`, 125 paints a second). The
  2026-12-01 log counted about 120 a second, and the plan's repeated-frame counter exists to show how many of those
  repeat the same guest frame. Each paint is about 8 ms of the presenter thread.

Changes:
- `app/src/android/s4_aaudio_driver.{h,cpp}` (new): AAudio output with a lock-free ring (one producer, the audio
  worker; one consumer, the AAudio callback; atomic indices only). Same pacing as the SDL driver: one permit per 256
  sample frames the device takes, plus a top-up to `audio_target_depth` after a gap. Same conversion, fold and gain
  (`sequential_6_BE_to_interleaved_2_LE`, `GetStereoFold`, `GetOutputGain`), same mute cvar, same underrun fades. A
  disconnect reopens the stream on its own thread. If AAudio does not open, the system falls back to the SDL driver.
  Switch: `s4_android_aaudio = false` in sonic4.toml. Logs `[aaudio] 10 s: ...` every 10 s: callbacks, frames with
  audio and of silence, queue range, permits beyond one per block, longest gap between callbacks.
- `app/src/android/s4_app_android.cpp`: `OnPreSetup` points the runtime's audio factory at the new system.
- `app/CMakeLists-android.cmake`: adds the source and links `aaudio`.
- `sdk/src/ui/presenter.cpp`: `ui_paint_min_interval_us` default on Android 8000 -> 16667 (at most 60 paints a second).

Checks done (no NDK here, so the real `s4_aaudio_driver.cpp` was compiled on Linux against header stubs and run in a
deterministic simulation, `test/` in the session, not in the repo):
- All checks pass: ring indices stay ordered and within the ring, only whole blocks are written, no NaN, the fade-out
  starts at the last sample and reaches zero without a step, the fade-in starts from silence, a disconnect reopens the
  stream, mute writes zeros.
- A 200 ms gap in the producer: with the top-up the queue is back at 6 blocks; without it (`audio_target_depth = 0`)
  it stays at 0 after the gap. The top-up is what refills the queue.

Not checked, and what would confirm it:
- AAudio on the Poco X8 Pro Max. The next log should show `[aaudio] stream started` and then `[aaudio] 10 s` lines. Read against the real 2026-12-02 baseline (see the 2026-12-03 correction below), not against the numbers this entry first quoted.
- Whether `setpriority(-16)` is refused for the AAudio thread (the `[aaudio] callback thread` line says which).
- The paint count: the `[presenter] guest output in the 600 paints` line should show about 60 paints a second, not 120.
- FPS: this change does not touch the guest CPU or the pipeline creation that the plateau of 11 to 13 swaps a second
  is attributed to in the plan. A higher rate is not expected from these two changes alone; the next step stays the
  plan's phase 2 (VSync and handheld height A/B) and phase 4 (guest CPU).

## 2026-12-03 (shader folder appears sometimes): two status files so the cause can be read on the phone; NOT built or run

Report: the shader folder shows in the game's data folder sometimes, and not other times.

What makes the folder appear (code, not measured):
- The export (s4_app_android.cpp, ExportShaderCache) runs at every start. It copies the internal
  cache/shaders/shareable folder to <external>/shaders_export. That folder is created by the game when it boots, which
  is after the export. So the first start after an install exports nothing; the folder shows from the second start, and
  only if the previous session had created the internal folder.
- The storage files are opened "a+b" at boot and written during play; they are flushed (fflush) at some points and
  closed at shutdown. A session that ends without a clean shutdown (the 2026-12-02 log ends with no shutdown lines,
  right after "the swapchain or the surface has become outdated") can leave them short or missing.
- A new APK signed with a different key cannot install over the old one: Android asks to uninstall first, and that
  clears the app's data (the internal cache included). The next start is then a first start again.
- The export's own log lines are printed before the log sink exists, so they may never appear. That is why the log
  does not say what happened.

Change (Android only; log files, no change to the game's behaviour):
- app/src/android/s4_app_android.cpp: <external>/shaders_status.txt at every start: whether the internal shareable
  folder was found, how many files were copied (and their bytes), and any failure per file.
- android/app/src/main/java/com/s4ep1/nx/GameActivity.java: <external>/apk_status.txt at every start: the version code
  and name, the first-install and last-update times, and a verdict: same install (data kept), or NEW install since the
  last start (data cleared).

How to read them on the phone (Android/data/com.s4ep1.nx/files/):
- apk_status.txt says "NEW install" on the start where the folder was missing: the uninstall-and-install path.
- shaders_status.txt says "internal shareable folder: not found" on a first start (expected), and "files copied: N"
  when the folder shows. If "failed:" lines appear, the copy failed and the reason is in the line.
- If the folder is missing on a start that is "same install", the storage was not written by the previous session
  (an unclean exit, see above). The fix is then a flush on the surface-lost path, not a change to the copy.

Not changed: the signing of the debug APK. If the CI keeps the key between builds, the install over the old one works;
the apk_status line will show whether the install was kept.
## 2026-12-03 (device log sonic4.log, 20:31 to 20:33; shader storage into the APK)

Log facts (the bottleneck lines are in it now):
- Swapchain MAILBOX this session (vsync off): the first MAILBOX session on the device. Guest swaps 44.8 per second
  (3983 total in 1 min 50 s), pacer steps 680 to 770 per 10 s (logic faster than 60 Hz), guest work 0.5 to 1.3 ms a
  step, pacer wait about 13 ms: the frame thread is waiting, not computing. MAILBOX did not lift the swaps above the
  FIFO sessions (38 to 58); the frame rate is set by the pacer and the present path, not by vsync alone.
- Presenter: "acquire and present" 7 to 57 percent of the time in the same session, with acquire near 0: the wait is
  inside present or the send, not the acquire. Needs the breakdown lines of the next run.
- Device audio: 231 to 234 callbacks gaps over 20 ms and 119 to 136 over 40 ms in every 10 s window. That is about one
  late callback every 40 ms (the earlier logs showed only the largest gap, 64 ms). Silence from missing frames: 0 to 11
  frames. This is the crackle path: the device is served late often, and the producer is 3 percent busy.
- Pipelines: 112 "Creating graphics pipeline state" in the first two minutes (26 in the first minute, 76 in the second),
  none after 20:33:38: the stutter source the shipped storage is meant to remove.
- Shader storage: "0 bytes loaded" and "no valid header (new file)": the phone had no storage from an earlier session
  and no shipped_shaders folder, so the session started cold. The driver pipeline cache was saved at the end (1.3 MB).
- The session ended at 20:33:44 with "the swapchain or the surface has become outdated" (the app left the foreground).

Change (Android; no game data in git):
- scripts/fetch_shipped_shaders.sh (new): downloads a zip from the secret SHIPPED_SHADERS_URL and puts its .xpso and
  .xsh files into android/app/src/main/assets/shipped_shaders/. Without the secret: no change.
- .github/workflows/android-native.yml: a step that runs the script before the APK build.
- .gitignore: android/app/src/main/assets/shipped_shaders/ (game-derived, never committed).
- android/app/src/main/java/com/s4ep1/nx/GameActivity.java: copies those assets to
  <external files>/shipped_shaders once per APK version (marker file). The native side (CopyShippedShaders) then uses
  them as before.
- docs/shipped-shaders.md: route B (inside the APK), with the steps and the caveats.

What to check in the next run with the zip: "[shaders] copied the shipped" and the start-up creation; the count of
"Creating graphics pipeline state" in play (112 in the 2026-12-02 session); the device gaps count (234 over 20 ms).

## 2026-12-03 (bottleneck log): one [bottleneck] line every 10 s with the stage times and the limits crossed; NOT built or run

Why: to aim each next change at a measured limit, the log should say, in one place, where the frame and the audio
time goes and which thresholds it crosses. Before this, the numbers were in five different lines from four files.

What it adds (log only; no behaviour change):
- sdk/include/rex/bottleneck.h and sdk/src/core/bottleneck.cpp (new, in rexcore, added to sdk/src/core/CMakeLists.txt):
  shared stage counters. rexcore is one library that every side reads, the same way guest_swap_count does.
- Fed by: the frame thread (guest work, pacer wait, step count: app/src/s4/s4_speed_diag.cpp); the presenter's
  600-frame breakdown (acquire, wait for the send and present, total: vulkan_presenter.cpp); the audio producer's
  10 s report (busy and wait: audio_system.cpp); the device report (gaps over 20 and 40 ms, silence frames:
  sdl_audio_driver.cpp); the XMA rate counter (frames, frames not at 48 kHz: xma_context.cpp).
- Two lines every 10 s, cvar s4_bottleneck_log (on by default on Android):
  "[bottleneck] 10 s numbers: ..." with guest work per step, pacer wait, steps, presenter share of the time, audio
  producer busy share, silence, device gaps over 20 and 40 ms, XMA frames and non-48k frames, memexport skips.
  "[bottleneck] 10 s limits: ..." with the flags crossed: game CPU over 8 ms a step; presenter acquire plus present over
  30 percent; producer busy over 50 percent; any device gap over 20 ms or 40 ms; any silence; any non-48k XMA frame;
  any memexport skip; pacer steps above 650 or below 550 per 10 s.
- Host check: rexcore's registry compiles (g++ -Wall -Wextra) and the counters add and clear as intended. The
  rest is not compiled (the SDK needs its third-party headers and the NDK).

Known gaps in the line (say so when it is read): pipeline creations are not in it (the presenter's "rebuilt N times"
is the only count there); the queue depth is on the device line, not in the registry.

What to read: the limits line names what crosses a threshold in each 10 s window. Start from the one that is
crossed most often across the session. The thresholds are a first guess, not a finding.
## 2026-12-03 (user report: crackles, music and effects slow): the log cannot yet tell why the content is slow

Report: crackling, music slowed down, sound effects slowed too.

What the 2026-12-02 log rules out (sonic4_2_.log):
- The producer makes 186.7 to 188.7 frames a second (187.5 = 48000 / 256 needed): the audio that leaves the game is
  at 48 kHz real time. The device takes 48 kHz (endpoint 6 ch, 48000 Hz). So playback speed is not set by the
  driver or the device.
- Silence from missing frames: 67 frames in the whole session. The crackle is the device side: callbacks stall about
  64 ms in every 10 s window (see the previous entry).

What is not known: how fast the guest's audio content is. The XMA streams carry their own rate (kIdToSampleRate:
24k, 32k, 44.1k, 48k). Nothing in sdk/src/audio resamples the decoded frames, so the guest mix must do it. If a stream
is played without that conversion, the sound is wrong in speed, and the direction depends on the mix. The log has no
XMA lines at all, so this cannot be checked from it.

Change (log only, Android default on):
- sdk/src/audio/xma_context.cpp: xma_android_rate_stats. Every 10 s, "[xma] frames decoded in 10 s: 24k M/S 32k M/S
  44.1k M/S 48k M/S other N (mono/stereo)". Counts per stream rate and channel layout, from the decoding thread.
  Host check: the counter logic compiles and the window fires after 10 s (the output format is the stub's).

What to read in the next log:
- If only 48k appears: the streams are at 48 kHz and the slow sound comes from the mix or the game's own tempo
  (not from the rate), so the next step is the guest mix side.
- If 24k, 32k or 44.1k appear with real counts: the streams are not at 48 kHz, and the next change is the rate
  conversion of the decoded frames (which needs its own test: compare a known loop's length against the rate).
- The crackle: "[audio] device gaps" (see the previous entry).

## 2026-12-02 (device log sonic4_2_.log, 19:34 to 19:56): vsync was on, so MAILBOX was not tested; the audio stall is the audio problem

What the log shows (3718 lines, 264 windows of 5 s for the guest swaps, 132 windows of 10 s for the audio):
- Presentation: at 19:34:32 the swapchain was MAILBOX ("vsync off" in the saved config). At 19:34:35.996 the saved menu
  choice "vsync on" recreated it as FIFO, and it stayed FIFO for the rest of the session. So the MAILBOX default of the
  first pass was overridden by the user's own menu setting. Nothing was measured on MAILBOX beyond the first 3 seconds.
- Guest swaps on FIFO: mean 42.3 a second, range 25.8 to 59.8, by 5-minute block 39.3, 39.4, 45.4, 42.9, 47.3. Rising
  slowly over the session; no dip to 11 to 13 as in the 2026-12-01 log.
- Pacer steps: 689 to 792 per 10 s (600 = full speed), so the frame thread steps about 1.2 to 1.3 times as often
  as the game's own 60 Hz. Presents held back 348 to 415 per 10 s (hold active).
- Audio producer: 186.7 to 188.7 frames a second (187.5 needed), callback mean 0.14 to 0.19 ms, busy 2.7 to 3.6 percent.
  Not the bottleneck. Game queue minimum 4 to 6 frames (the top-up target is 6; the queue is above it, so the target
  is not what limits the audio).
- Silence from missing frames: 67 frames in the whole session, in one window only.
- Device side: 498 to 501 callbacks per 10 s, request 18432 to 23040 bytes (16 to 20 ms). In EVERY 10 s window the longest
  gap between device callbacks was 63 to 65 ms (once 138 ms in the first window). The producer's worst wait was
  62 to 65 ms in the same windows. So the device asks late, once or more per 10 s, and the producer makes no frame
  meanwhile. The log does not say how many gaps there were: only the maximum.
- Guest work on the frame thread: mean 0.4 to 1.5 ms; worst single frame 40 ms in one window (not an audio cause).

Reading: the audio is not produced slowly (the producer is idle most of the time). The audible problem, if it is a
crackle or a gap, comes from the device callback stalling about 64 ms. Not yet known which thread is late: the AAudio
callback thread runs at normal priority here, while the Audio Worker is at nice -16 (accepted).

Changes in this pass (Android only, log plus one priority request):
- sdk/src/audio/sdl/sdl_audio_driver.cpp:
  - audio_android_callback_nice (default on): the SDL callback thread (AAudio's) at nice -16, once, from its first
    callback. The log says whether the device accepted it ("[audio] SDL callback thread tid N at nice -16", or refused).
  - "[audio] device gaps: N over 20 ms, M over 40 ms": the count, not only the maximum, per 10 s window.
- Earlier passes (MAILBOX default, target depth 6, underrun fade, sustained performance mode): unchanged.

What to check in the next log:
- "[audio] SDL callback thread tid N at nice -16": if refused, the priority change did nothing.
- "[audio] device gaps": if the counts fall to 0 over 20 ms, the priority was the cause. If they stay the same, the
  callback thread is not being scheduled late by priority, and the next step is to log what runs at the same time
  (the presenter's paint and the guest's frame step timestamps around each gap).
- If the vsync is set off in the menu, MAILBOX is used: check "[present] ... the swapchain uses MAILBOX" and compare
  the swaps and the gaps with this log (FIFO, vsync on). This is the first real test of the MAILBOX default.

## 2026-12-02 (second pass, other ports): underrun fade and sustained performance mode; NOT built or run

Search (ReXGlue issues and forks, Liberty Recomp Android and its Mali fork, Blue Dragon Android, GoldenEye Recomp,
Army of Two recomp, vbagx, AudioFree, the Android docs):
- rexglue-sdk #500: WaitMultiple polled every 1 ms and used 75 % of a core in the audio worker. This tree already
  has the event-driven wait (thread_wait_blocking, on by default in threading_posix.cpp): nothing to do.
- rexglue-sdk v0.10.0 #403 (audio stretch, keep SDL timer resolution): the timer call is for Win32 and Linux; the
  Android build does not use it. Not ported.
- Army of Two recomp (ReXGlue SDK fork): "audio underrun fade". vbagx 3.0.1, AudioFree and Chromium's audio fader use
  the same ramps. This tree cut straight from the last sample to zero at each underrun, which the ear hears as a click.
- Liberty Recomp Android 0.5.9.2: sustained performance mode for steadier frame rates on long sessions.
- Blue Dragon Android v2 (ReXGlue): an FPS limiter and vsync that fought each other caused a periodic stutter. This
  tree has no frame limiter on the MAILBOX path (the pacer and the present mode are the only timing), so no change.

Changes (Android only; other platforms keep their defaults):
- sdk/src/audio/sdl/sdl_audio_driver.cpp: audio_underrun_fade_ms (Android 3 ms, other platforms 0 = as before). Silent
  frames: the last sample decays linearly to zero over the fade. The first audio after silence rises from zero over
  the same time. Applied on the normal output path only; the burst diagnostic is unchanged.
  Host check (g++, helper copied from the file): fade-out 0.5 to 0 in 144 samples; fade-in from 0 after silence
  (0.44 at sample 128 of 144); 0 ms is a no-op.
- android/app/src/main/java/com/s4ep1/nx/GameActivity.java: Window.setSustainedPerformanceMode(true) in onCreate
  (API 24+, minSdk 29 is fine).

What to check in the next log:
- Listening test: the clicks at each gap should be gone. "[audio] device" lines unchanged (the gaps are still there,
  only their edges are smoothed).
- "[fps] guest swaps": with the sustained mode the peak may drop while the steady rate rises. If the first minutes are
  slower than the 2026-12-01 log and the late minutes are steadier, keep it. If both are slower, remove the override.
- "[thermal]": the sustained mode should keep the status from rising in the plateau.

## 2026-12-02 (performance pass): MAILBOX on Android, deeper audio cushion; NOT built or run

Evidence used: the 2026-12-01 device log (performance-plan.md), the 2026-12-02 late log (presenter at 8.3 ms a paint,
Acquire 6.1 to 6.9 ms mean), and the presenter's own comment on the Switch (IMMEDIATE, 2026-11): FIFO quantizes the
frame to 16.7, 33.3, 50.0 ms, so a frame that misses one vblank waits for the next one. The Android build has been on
FIFO since 2026-11 ("heat"), and the plateau at 11 to 13 swaps a second is that quantization.

Changes (Android only; other platforms keep their defaults):
- sdk/src/ui/vulkan/vulkan_presenter.cpp: vulkan_allow_present_mode_mailbox defaults to ON on Android (new macro
  REX_VULKAN_ALLOW_MAILBOX_DEFAULT). The surface still falls back to FIFO_RELAXED, then FIFO, if MAILBOX is not offered.
  IMMEDIATE stays off on Android. Switch the cvar off to return to FIFO.
- sdk/src/audio/sdl/sdl_audio_driver.cpp: audio_target_depth on Android 3 -> 6 frames (16 -> 32 ms). Still capped by
  audio_maxqframes (8).

Side effect to know: with a non-implicit-vsync surface, presenter.cpp (kGuestOutputThreadImmediately) presents from the
guest output thread instead of the UI thread. That is the path the Switch already runs with IMMEDIATE.

What to check in the next log (each line confirms or rejects a change):
- "[present] the surface offers ...; the swapchain uses MAILBOX": if it says FIFO, the device does not offer MAILBOX
  and nothing changed.
- "[fps] guest swaps" should move up from 38 toward 60. If it does not, the presenter was not the limit: vulkan_allow_present_mode_mailbox = false and compare.
- "[present] rhythm 10 s": the new-image buckets should concentrate at 16.7 ms.
- "[thermal]" next to "[fps]": if the status rises to severe while the rate is steady, the heat concern of 2026-11 is real and the cvar goes back to false.
- "[audio] device" line: the game queue minimum should be 3 or more; silence should fall below the 12 percent of the last logs.

Not changed here: the prefill count is not added to the driver's permit estimate (g_permits starts at 0), so the first
callbacks release up to 3 extra permits; harmless (the semaphore caps them) but it should be fixed with the next
audio change. The external notes (LibertyRecompAndroid 0.5.9.2: sustained performance mode; GoW2 Android kit: FIFO
plus a coarse sleep and spin for the last millisecond of pacing) were read; the pacing one is the cap already in
s4_speed_diag.cpp and stays off until its test.

## 2026-12-02 (late night): audio queue top-up (first real change of this round)

Why: after any gap the driver released one permit per frame played, which only replaced the frame just played. The queue
therefore never refilled to the level of the prefill; the log showed the queue at 0 to 8 with a constant 12 percent
silence. The prefill of step 1 only helps at start.

Change (sdk/src/audio/sdl/sdl_audio_driver.cpp): the driver counts the permits it has released and not yet turned into
frames (g_permits). Each callback releases one permit per frame played, plus the deficit to audio_target_depth
(Android default 3 frames, about 16 ms; 0 elsewhere, which is the old behaviour). Silence also tops the queue up. Log:
"[audio] target depth N: M permits released beyond one per frame played in 10 s".

Test plan: the queue minimum in "[audio] device" lines should stay at 3 or more after the start. Silence should fall
if the game makes audio faster than the device plays it on average. If the silence stays at about 12 percent, the
producer is slower than real time, and the producer measurement ("[audio] producer 10 s") decides the next step.
Checked: a host harness of the top-up function (target reached, semaphore limit respected, target 0 unchanged).

## 2026-12-02 (night): measurement for the frame rhythm (step A), log only

Added (no behaviour change):
- sdk/src/ui/vulkan/vulkan_device.cpp: "[present] device extension X: offered / not offered" for VK_GOOGLE_display_timing,
  VK_EXT_present_timing, VK_KHR_present_id, VK_KHR_present_wait, the fifo_latest_ready pair, VK_KHR_shared_presentable_image,
  and the swapchain_maintenance1 pair. Logged once at device creation.
- sdk/src/ui/vulkan/vulkan_presenter.cpp:
  - "[present] the surface offers: ...; the swapchain uses ..." at swapchain creation, listing every mode by name.
  - present_rhythm_stats (default on Android): every 10 s, "[present] rhythm 10 s": the interval between every present
    (paint) and between new game images, in buckets <4, 4-8, 8-12, 12-16.7, 16.7-20, 20-25, 25-33, 33-50, >=50 ms.

What to read in the next log:
- Whether VK_GOOGLE_display_timing or VK_EXT_present_timing is "offered". If not, Swappy-style timestamps are not possible
  on this driver and the options are the present mode and the game's own pacing.
- Whether MAILBOX is in "the surface offers". If it is not, the mode choice is FIFO or FIFO_RELAXED only.
- The new-image buckets: at 60 Hz a steady game shows 16.7 (one refresh) almost always; at 120 Hz, 33.3 (two refreshes).
  Spread across the buckets is the judder. The paint buckets show the presenter's own cadence.

## 2026-12-02 (evening): device log sonic4.log (18:47), the first run of the Android changes

Result of the changes (from the log, 18:47:37 to 18:48:22):
- Audio worker: "[audio] worker thread tid 10866 at nice -16" was accepted by the device.
- Performance hint: "[s4 hint] session created" (Android 13 or newer). Guest work per frame is now 0.83 ms (was 3.1 ms,
  the interval figure was the old wrong report).
- Present hold: active. "held back 352 / 410 / 274 / 393" against "woke 174 / 104 / 106 / 53" in the four 10 s windows,
  77 percent held. Guest swaps rose from 38 to 44 a second on average (min 35.7, max 55.3).
- Pacer steps are still about 75 a second, 1.7 per swap (was 1.9). The hold removed a share of the wakes, but the rest of
  the extra steps come from the deadline itself, not the Presents. Next: read sub_82488738 (sets the deadline) against
  the NX note before changing anything.
- Audio did NOT improve in the way it was expected: silence 11.5 to 12.5 percent in every window, the same whatever the
  swaps (35.7 to 55.3). The queue minimum is still 0 and the prefill of 3 frames does not keep it up. A constant share
  of silence that does not follow the game's frame rate points at the audio producer: it makes frames more slowly than
  the device plays them (5.33 ms each). Not yet measured.
- No shipped shader cache in this session ("0 descriptions on disk"); 86 pipelines created, all between 18:47 and 18:48.

Change in this step (log only, no behaviour change): sdk/src/audio/audio_system.cpp, audio_android_producer_stats (on by
default on Android). Every 10 s: "[audio] producer 10 s: N frames made ..., callback mean/worst ms, waiting for the device
mean/worst ms, busy percent". If the callback mean is near 5.33 ms or the busy share is near 100 percent, the producer
is the limit; if the wait is long, the device is not asking and the cause is elsewhere.

## 2026-12-02 (late): Android changes from the 17:50 log (audio, Present hold, perf hint); NOT built or run

Evidence (sonic4_1_.log, 17:50:50 to 17:54:25, Poco X8 Pro Max, Mali-G925): guest swaps mean 38.2 a second (min 29.2,
max 59.3); pacer steps about 734 per 10 s; guest work 3.1 ms a frame, pacer wait 12.7 ms; 122 pipelines, all before
17:53:25; audio 12.0 percent silence (4,716 of 39,342 frames), longest gap between device callbacks 145.5 ms, game queue
0 to 8 frames in every window; vsync on (FIFO); no "[s4 hint]" line and no "[thermal]" line in the log.

Changes (Android only unless said; no build run):
- sdk/src/audio/audio_system.cpp: audio_android_prefill (default 3 on Android, 0 elsewhere) sets the first count of the
  client semaphores, so frames are made ahead at start. audio_android_nice (default on Android) calls setpriority(-16)
  on the Audio Worker thread (THREAD_PRIORITY_AUDIO). The old set_priority(15) is SCHED_FIFO, which an Android app is
  refused, so it never applied on Android. The [audio] line says whether nice -16 was accepted.
- app/src/s4/s4_speed_diag.cpp:
  - Performance Hint API loaded with dlsym (s4_perf_hint, default on). The game still builds for android-28. It now reports
    the guest's own work per frame, not the frame interval (the interval held the pacer's wait, about 12.7 ms of 13.7).
  - The frame stats now subtract the previous step's pacer wait, not the current step's (the old code mixed the two).
  - s4_android_pacer_hold (default on): the s4_pacer_fix rule of the Switch, at the game's Present wrapper
    (sub_8249E2F8). A Present after a deadline step runs with the object word 0x82586118 cleared, so its wake is skipped,
    and the word is restored afterwards. The "woke / held back" counters are now real on Android.
  - s4_pacer_cap stays off: the 2026-12-02 cap test lowered the swaps.

What to check in the next log (each line that confirms or rejects a change):
- "[audio] worker thread tid N at nice -16" or "setpriority(-16) refused": which one the device gave.
- "[audio] SDL in 10 s": silence share should fall below about 2 percent; "longest gap" below about 30 ms; "game queue"
  minimum at 1 or more.
- "[s4 hint] session created" (Android 13+) or "no Performance Hint API". Then "[s4 frame] guest work": should be near
  the reported work.
- "[s4 speed]": "Presents that woke ... held back N" now non-zero. Pacer steps per swap should move toward 1.0.
- "[fps] guest swaps": should rise from about 38 toward 60. If it falls, set s4_android_pacer_hold = false and s4_perf_hint = false in
  sonic4.toml and compare again (the two are separate changes; test them one at a time).
- Vsync: test off and on on the same scene (performance-plan.md, phase 2).

Not done here: the shipped_shaders folder is data, not code (copy the folder to the app's external files folder, see
app/src/android/s4_app_android.cpp:141). Not built: the NDK and the codegen output (default.xex) are not in this session.

## 2026-12-02 (audio, other ports): SDL's low-latency mode on Android

- The bundled SDL is 3.5.0. The SDL 3.2.10 Android crackling was fixed in 3.2.12, so that bug is not in this build.
- SDL's AAudio backend (sdk/thirdparty/sdl3/src/audio/aaudio/SDL_aaudio.c) opens the stream in LOW_LATENCY performance
  mode unless SDL_HINT_ANDROID_LOW_LATENCY_AUDIO is "0". That hint is on by default. SDL's own header says: "Some
  devices have poor quality output when this is enabled". The repo never set it, so every Android build so far ran
  in the low-latency mode, with a buffer of a few milliseconds.
- LibertyRecompAndroid (vaduur, 0.5.9.3, GTA IV on the same stack: ReXGlue, SDL3, Vulkan) fixed its audio stutter the
  same way: "Audio now opens in Android's normal mode instead of its low-latency mode, whose buffer is only a few
  milliseconds long. Short CPU hiccups no longer turn into gaps." Its 0.5.7.7 notes also tie audio queue length to
  the lag (--audio_maxqframes=32, about 170 ms); the repo's audio_maxqframes default is 8 (about 43 ms).
- Change (Android only, sdk/src/audio/sdl/sdl_audio_driver.cpp): cvar audio_android_low_latency, default off. Before
  SDL's audio subsystem starts, the hint is set to "0" (off) or "1" (on, SDL's default).
- Checked on the host: desktop branch compiles; Android branch compiles with the macro forced on. Not built with the
  NDK, not run on a device.
- Evidence to look for on the next run: logcat lines from SDL's AAudio backend, "Audio playback underflow, missed N
  frames", should be fewer or gone. If they are still there with the mode off, the underflows come from the guest's
  audio production (our queue ran dry), not from the device buffer. Compare with the audio_dump_output_s dump.

- The game's log now measures the device side itself, in the same 10 s "[audio]" line as before (sonic4.log):
  "[audio] device: N callbacks; request A-B bytes (X-Y ms of audio); longest gap between callbacks G ms; game queue
  C-D frames (low-latency on|off)".
  - Why: SDL's own underflow message ("Audio playback underflow, missed N frames", SDL_aaudio.c) is compiled out
    (LOGI is #if 0 in this SDL), so no SDL log shows an underflow. A gap between device callbacks is the same event
    seen from our side.
  - Request size: the bytes the device asks for per callback. With low-latency on it should be a few ms, with it off
    more. That shows whether the hint took effect, without reading the logcat.
  - Game queue: the guest frames queued when the device asks for audio. Near 0 means the game is behind.
  - Reading it: a longest gap above about 10 ms, or a game queue that reaches 0, with frames of silence in the same
    window, is a gap the player hears. No gaps with the mode off means the change worked.

Not changed (candidates for later, each needs its own test):
- audio_maxqframes 8 to 16 or 32: more queue, more lag. Only if the mode change does not stop the gaps.
- The audio worker thread runs at normal priority on Android (the Switch raises it, audio_diag_critical_priority only
  acts on Win32). No Android API for it has been checked yet.

## 2026-12-02 (later): ultrawide, the screen-size constants and the load sites in default.xex

- sonic4.toml not showing for the player: the phone still had the build from before the change. The file only appears
  once an APK with the new code runs (ReXApp writes DefaultConfigFile() when config_path is missing). The log and the
  shaders folder already appear in the same external folder, so the new file should land next to them.
- Screen size in the guest code (image base 0x82000000, from the decrypted default.xex):
  - the constant table at 0x820940C0 holds 1280 at 0x82094358, 720 at 0x82094220, 1/1280 at 0x82094AEC, 1/720 at
    0x82094AF0 (the 16/9 float at 0x82094AE8 has no direct load found yet);
  - sub_82488CA0 (the code after the pacer call sub_82488B10) loads 1280 and 720 and stores them into the rectangle
    global 0x824F1378 (width at +8, height at +0xC, flag at +0x10), then normalizes with 1/1280 and 1/720 (0x82488E00 to
    0x82488E28). This looks like the viewport and the 2D layout space;
  - 0x82161D4C loads 720 and 1280 into a rectangle at r25 (+0xC and +8), flag +0x10 = 1, then calls 0x82164AE8.
- 4:3 at 0x82000778 is loaded at 0x821D9DDC, 0x821D9F1C and 0x821D9FD8 (not yet read; may be a camera aspect).
- The kernel export VdQueryVideoMode is ordinal 0x1CA. Not yet confirmed whether the game imports it: the XEX import
  table parse in this session did not give a clean list. If it does, the game's screen size follows the video mode
  cvars, and the presenter's aspect (display_aspect_ratio) follows the same mode. That is the path the Jim port uses
  (ewj/src/settings.cpp, PinGuestVideoMode).
- Other ports checked: Jim (video mode cvars, letterbox fix: the presenter fits the guest mode's aspect, so a wider
  mode without a wider render would stretch); Renut widescreen.cpp (Nuts&Bolts addresses, the approach: guest screen
  width changed, pools resized, Hor+ projection); LoS1-nx (same XDK 11626, its D3D map is upstream and not in this
  repo). None of them gives Sonic 4's projection directly.
- Needed before any change: confirm the projection setter (4:3 loads at 0x821D9DDC), whether the 1280 and 720 loads
  are the backbuffer or only the 2D layout, and whether VdQueryVideoMode is imported. Only then widen the guest
  constants and the video mode together, so the presenter and the render match. Verify with a CI build and the device.

## 2026-12-02 (late): sonic4.toml on Android moves to the external folder; ultrawide, first look at default.xex

- Why sonic4.toml never showed up: on Android the config was read from the app's internal folder
  (InternalStorage() / sonic4.toml, /data/data/com.s4ep1.nx/files), which adb push and file managers cannot reach, and
  nothing wrote a default file. The log had already gone to the external folder (LogFolder()).
- Change (Android only, app/src/android/s4_app_android.cpp): config_path and the port menu use LogFolder() / sonic4.toml.
  A config in the old place is copied once if the new one does not exist. DefaultConfigFile() writes a commented
  sonic4.toml on first start, so the file exists to edit. Not compiled; the host has no Android headers.
- Where it is on the phone: the app's external folder (normally /storage/emulated/0/Android/data/com.s4ep1.nx/files/).
  On Android 11 and later a file manager does not browse Android/data; adb can push there:
  adb push sonic4.toml /storage/emulated/0/Android/data/com.s4ep1.nx/files/sonic4.toml

Ultrawide (not done; first analysis):
- The presenter fits the 16:9 guest image to the surface's height and pillarboxes it on 2772x1280 (about 2276 px of
  image, about 248 px of bar on each side). A presenter-only change can only stretch, crop, or blur, so the wider view
  has to come from the game (projection, and the 2D layout that is positioned in a 1280x720 space).
- The repo's widescreen.cpp is Nuts&Bolts code on Renut (addresses of that game) and is not built for Android. It does
  not apply to Sonic 4.
- default.xex (SHA-256 0a2525018d...) unpacked with tools/xex_unpack.py (image base 0x82000000, 0x5D0000 bytes).
  Float constants found in the image: 16/9 at 0x82094AE8, 1/1280 at 0x82094AEC, 1/720 at 0x82094AF0, 1280 and 720 at
  0x82094358 and 0x82094220, and 1280/720 at 0x8200076C/0x82000770. Not yet found: the code that loads these (no lfs with
  displacement 0x4AE8 on that page; the 0x82014AE8 references are pointer tables).
- Next: find the loads through the table pointers, then the D3D9 SetVertexShaderConstantF calls that carry the
  projection. Only the 3D projection should widen (Hor+). The 2D sprites use the 1280x720 space and need their own
  anchoring. Verification needs a CI build and the device.

## 2026-12-02 (night): audio dump on Android goes to a writable folder

- Recording of the user (Screenrecorder-2026-12-02-16-44-05-538.mp4, cap-on build, FPS overlay 49.8): the device audio
  has 2 to 4 ms dips that repeat about every 80 ms (12.5 Hz and harmonics), about 13 % of the time. They do not line up
  with the recorder's video frames (41.3 ms). The driver log for the same period shows no missing blocks, so the cause
  is not located yet.
- Problem found: audio_dump_output_s writes audio_output.wav to the executable folder. On Android that is /system/bin
  (read-only), so the dump never worked there.
- Change (Android only, sdk/src/audio/sdl/sdl_audio_driver.cpp): DumpFolder() returns the app's external storage folder
  (SDL_GetAndroidExternalStoragePath), or the internal one. Desktop is unchanged (GetExecutableFolder).
- Checked on the host: the file compiles on the desktop branch, and the Android branch compiles with the macro forced on
  and SDL_PLATFORM_ANDROID defined. Not built with the NDK, not run on a device.

Test (after a CI build): in sonic4.toml set audio_dump_output_s = 10 and audio_dump_output_from_s = the second where the
dips show up. The file is written once, to the app's external folder (normally
/storage/emulated/0/Android/data/com.s4ep1.nx/files/audio_output.wav). Compare its dips with the screen recording over
the same seconds: dips in the dump mean the cause is in our output path; dips only in the recording mean Android's mix.

## 2026-12-02 (evening): the frame cap test; cap off by default, audio path test added

Evidence (Poco X8 Pro Max, two sessions of 14:23 to 15:06 and 15:31 to 15:55, sonic4.log, cap on):
- [s4 speed]: pacer steps 594 to 598 every 10 s. The first check of the 2026-12-02 entry is met: steps fell from 754 to 835
  to about 600. So the extra steps were the cause of the 1.3x logic speed, and the cap removed them.
- [s4 cap]: held back 570 to 593 of about 596 steps, and waited 4300 to 5460 ms in total every 10 s. The entry expected
  "a few tens of ms". That did not happen: the cap sleeps on almost every step, about 8.6 ms each, so it is pacing every
  frame and not only the early ones. The pacer's own wait (about 7.7 ms, [s4 frame]) is a second sleep in the same frame.
- [fps] guest swaps, the counter in command_processor (VdSwap packets processed): 45.5 a second on average over 810
  five-second windows, 40 to 50 in most, down to 30. The phase 1 log of 10:21 (cap off, same device) had 59.5 to 60.1.
  Steps stayed at 60 a second, so about one step in four no longer produces a swap. This matches the presenter: 240
  new images per 5 s (48 a second) against 120 paints a second, so half the paints repeat the last image, unevenly.
- [s4 frame]: interval mean 16.8 ms, worst 33 ms in one window, over 33 ms in 2 frames in the whole session. The frame
  thread's own work is about 2 ms, so the game is not CPU bound.
- [audio]: 1875 to 1879 blocks with data every 10 s (48 kHz, 256-sample blocks: the expected count). 22 silent blocks in
  the whole session, all in two windows: at start (14:23:53) and at 15:31:24, which is the restart of the audio endpoint
  and the pipeline burst (94 pipeline creations in that 5 min window, 131 vertex_shader_not_found). The audio driver
  delivers the game's audio in real time. The log does not show underruns that would explain choppy audio.
- The endpoint is reported as 6 ch, 48000 Hz, format 0x8120 (float32). The multichannel path is therefore the one in use.
- Pipeline creations: 432 "Creating graphics pipeline" lines. 196 fall in the first 20 minutes of the first session and 140 in the 15:30 window (a level start); the rest are spread out.

Diagnosis (what the numbers show, and what they do not show):
- Shown: the cap is the most likely cause of the drop from about 60 to about 45 guest swaps a second. The only change
  between the two sessions is the cap (the phase 1 build had no cap). It is not yet shown on the same scene: the A/B below
  is the test.
- Not shown: why the cap lowers the swap rate. The swap counter is incremented on the command processor thread, and the
  cap changes the timing of the frame thread's steps. The mechanism is not known.
- Not shown: the cause of the choppy audio. The silence counts are too low to be the cause. Candidates, each to test:
  the 6 ch device stream (audio_sdl_force_stereo), the audio worker running at normal priority on Android (the Switch runs
  it above the game threads; audio_diag_critical_priority only acts on Win32), and the frame thread's cap sleeps
  delaying the input and the picture. Do not treat any of them as the cause until the test shows it.

Changes in this step (Android only; host syntax check of the audio driver passed, with the Android branch forced on;
the APK is not built yet, the build runs in CI through .github/workflows/android.yml; not run on a device):
- app/src/s4/s4_speed_diag.cpp: s4_pacer_cap default is now false. The cap stays available. The description gives the
  reason.
- sdk/src/audio/sdl/sdl_audio_driver.cpp: new cvar audio_sdl_force_stereo (default false), declared only under
  REX_PLATFORM_ANDROID, so desktop builds do not get it. When on, the output opens as stereo even if the device reports
  6 channels (the existing stereo fallback, reused). Off, nothing changes.

Tests to run next, one at a time, same scene, 60 s each, one numbered log per run:
1. Baseline: this build, cap off. Expect guest swaps near 60 a second and steps near 600 (if steps stay near 780 the
   pacer is not capped, so check the [s4 speed] line). If swaps stay near 45, the cap was not the cause.
2. vulkan_submit_on_primary_buffer_end = false in sonic4.toml (a config change only). The Jim Earthworm port
   (earthworm-jim-hd-recompiled, ewj/src/settings.cpp, ApplyRuntimeOverrides) turns this off for D3D12 because a submit at
   every primary buffer end stalled its game to about 27 ms a frame. Expect guest swaps to rise toward 60 if the submits
   are the limit. This is the first candidate for the lower frame rate on the GPU side. Mali is untested with it.
3. audio_sdl_force_stereo = true in sonic4.toml, with test 1's settings. Compare the audio by ear and with the silence
   counts. The silence counts should stay about the same, so this test is about how the audio sounds.
4. Only if 1 to 3 do not explain the audio: the audio worker priority on Android (the Switch's critical-priority setting).
   Needs its own build and a log line that says whether the device accepted the priority.

Not done here: the shipped shader cache (no shipped_shaders folder on the device in this session), the stored-pipeline
skip (vertex_shader_not_found, 131 in the 15:31 window), and the Present hook on the Vulkan path.

## 2026-12-02: Android frame cap (phase 3, first step); the game ran about 1.3x in logic

Evidence (the Poco X8 Pro Max session of 10:21 to 10:33, phase 1 build, sonic4.log):
- [s4 speed], every 10 s: pacer steps 754 to 835 (600 = full speed), mostly 760 to 800.
- [fps], the same windows: guest swaps 59.5 to 60.1 a second. [s4 frame]: 383 frames in 5 s, interval mean 12 to 14 ms.
- [presenter]: 600 paints every 5 s, about 295 to 299 of them new (the game's images: about 60 a second, the same as
  the swaps). The other half are repeats of the last image (the paints run at about 120 a second, the game makes
  about 60 frames). So the picture rate matches the swaps; the extra steps are in the game's logic, not in the images.
- The Present counters ([s4 speed] woke / held back) are 0 here, as the CMake comment says: the Present hook is
  Renut's and is not built for Android. So the pacer fix (s4_pacer_fix) is not active on Android.
- 51 "vertex_shader_not_found" errors at 10:24:18.146, the start of the session: stored pipelines whose vertex shader
  is not loaded yet are skipped (pipeline_cache.cpp, the stored-description loop), so they are compiled later during
  play. Not changed here; see the plan below.
- config/default: app/src/android/s4_app_android.cpp sets frame_cap = "60", but the frame_cap cvar is defined in
  rr6_keys.cpp, which the Android build does not compile. Nothing on Android reads it.

Hypothesis (not yet tested on the device): with no Present hook, a late frame gives the game a deadline step and a
Present step close together, so the frame thread steps about 77 times a second at 60 swaps a second.

Change: app/src/s4/s4_speed_diag.cpp (Android only): the pacer hook waits, if needed, so that no two frame steps are
less than one 60 Hz period apart (cvar s4_pacer_cap, default on; set s4_pacer_cap = false in sonic4.toml to turn it
off). A step that comes early is delayed; a frame longer than 16.67 ms is not changed. The frame cap's waits are
subtracted from the guest work figure, so "guest work" stays the guest's own time. Log additions: a [s4 cap] line
every 10 s (steps held back, time waited) and "over 33 ms N" on each [s4 frame] line.

Checked on the host, not on a device: the real s4_speed_diag.cpp compiles against stub rex headers, and a harness
(not in the repo) gives 60.0 steps a second with the cap on and no guest work (smallest gap 16.74 ms), 60.0 with 3 ms
of guest work, and 40.0 with 25 ms frames either way (the cap does not slow a late game). The NDK build and a device
run have not been done.

What to check in the next Android log (the test, and the result that would confirm it):
- [s4 speed]: steps should fall from about 780 to about 600 in 10 s with the cap on. If they do not, the hypothesis
  is wrong and the extra steps have another source.
- [s4 cap]: held back should be a large share of the steps, and waited a few tens of ms per 10 s.
- [s4 frame]: interval mean should sit near 16.7 ms; over 33 ms should be 0 or very low. Compare with s4_pacer_cap = false
  on the same scene, 60 s each, one numbered log per run.
- Picture and audio: no stutter from the added waits, no speed change in the menus or the cutscenes.

Not done in this step (see performance-plan.md, phase 3):
- The stored-pipeline skip (vertex_shader_not_found): load the shaders that the stored pipelines need before creating
  them at start-up, or defer the skipped ones to the first use with a placeholder. Needs a device test of the
  first-minute stutter.
- The Performance Hint report: it reports the whole frame interval (about 13 ms of it is the pacer's own wait) as work.
  Reporting the guest work alone is the Android guidance, but it would let the clocks drop, so it needs its own A/B test.
- The frame_cap key in the default config: either define the cvar on Android or remove the key. Left as it is so this
  change stays small.

## 2026-11-30 (night): APK ships an x86_64 librexruntime.so (logcat 6, dlopen failed)

- Logcat 6: the app starts, then the SDL error dialog: "dlopen failed: .../lib/arm64/librexruntime.so is for EM_X86_64
  (62) instead of EM_AARCH64 (183)". The 4 GB reservation step is not reached: the app never gets to run the game.
- Cause: scripts/android_game_build.sh searched "app/build-android sdk/out" for librexruntime.so and librexgpu-xenos.so.
  sdk/out holds the host build of the SDK (x86_64, with the codegen tool), and find returns the first match, so the
  host library was copied into jniLibs. The workflow caches sdk/out, so it also comes back on every run.
- Change: the script searches only app/build-android for those two libraries (libSDL3.so also sdk/build-android),
  and copy_lib refuses any library whose ELF machine is not AArch64 (readelf), so a wrong copy fails the build.
- CI run (logs_125828731253): the build failed with "No se encontró librexruntime.so en el build de Android". The
  SDK's Android build writes to sdk/out/linux-arm64 (the xenos plugin link line shows it); the host build is
  sdk/out/linux-amd64. The script now searches app/build-android and sdk/out/linux-arm64 for the runtime, the plugin
  and SDL3, and never sdk/out/linux-amd64.
- Risk: if the Android build of the runtime is not under app/build-android, the build now fails with a clear error
  instead of copying a wrong file. The fix would then be to add that directory to the search.

## 2026-11-30 (evening): Mali device and swapchain work; 4 GB guest reservation fails (logcat 5)

- Logcat 5 (POCO X8 Pro Max): Mali-G925-Immortalis MC11 accepted, memexport draws skipped as logged, Vulkan 1.3 device
  created, swapchain 2772x1280 created (MAILBOX). Then "Unable to reserve the 4gb guest address space", "Runtime::Setup
  failed: memory init failed", exit.
- Cause: rex::memory::AndroidInitialize() (memory_posix.cpp) resolves ASharedMemory_create from libandroid.so. Nothing in
  this SDK calls it, so the reservation falls back to /dev/ashmem, which Android disables for targetSdk 29 and up.
  The ReXGlue Android fork (src/core/main_android.cpp) and NFSMW's docs/android.md describe the same failure and call
  memory and thread AndroidInitialize from the app entry.
- Change: app/src/android/s4_entry_android.cpp calls rex::memory::AndroidInitialize() and rex::thread::AndroidInitialize()
  before RunWindowedAppMain. rex::filesystem::AndroidInitialize is declared but not defined in this SDK, so it is not called.
- Also in this round: useLegacyPackaging in build.gradle.kts (as the fork's template does).
- Not verified yet: the reservation, the first frame, and whether the guest runs on this device.

## 2026-11-30 (later): Mali-G925 has no vertexPipelineStoresAndAtomics; Android device kept

- Logcat 3 (after the lookup fix): the plugin loads and Vulkan starts. Device 0 is "Mali-G925-Immortalis MC11" and it
  is rejected: "doesn't support vertexPipelineStoresAndAtomics". Then "Graphics presentation setup failed".
- Vertex memory export has a compute-shader fallback already in the code (SpirvShaderTranslator's
  kSysFlag_ComputeMemExport* and compute_memexport_vertex_count, command_processor.cpp). The three checks that
  blocked it were kept "for parity".
- Change, Android only (REX_PLATFORM_ANDROID): the device is kept without the feature (log at info), the command
  processor's init check no longer fails, and the vertex memexport draw check is compiled out on Android. Desktop
  behavior is unchanged.
- Logcat 4: the vertex check passes ("uses the compute fallback" logged), then the device is rejected for missing
  fillModeNonSolid under vulkan_require_fill_mode_non_solid. Fixed by defaulting that existing cvar off on Android,
  as on macOS; the solid-fill fallback (pipeline_cache.cpp, command_processor.cpp) handles line and point modes.
- Reference: the ReXGlue Android fork (rexglue-android-android, tested on a POCO X7 Pro with Spider-Man and PvZ)
  does the same gating, and skips vertex memexport draws when vertexPipelineStoresAndAtomics is missing instead of
  running a compute fallback. We now skip too (command_processor.cpp, Android only): the compute path is untested.
  Its Gradle template also sets packaging jniLibs useLegacyPackaging = true, now in android/app/build.gradle.kts.
- Not verified yet: the compute fallback has not run on any device. Sonic 4's use of vertex memexport is unknown.
  Check the next logcat for memexport or compute errors, and for the log line that says the compute fallback is used.
- Checked: vulkan_device.cpp compiles with clang 20 as C++23 (host syntax check). command_processor.cpp could not be
  checked to the end: the host include set conflicts with system headers (time.h). Its error set is the same before
  and after the change.

## 2026-11-30: Android first boot fails on the GPU plugin lookup (logcat, Poco X8 Pro Max)

- Logcat from the Poco X8 Pro Max (Xiaomi 2602BPC18G, 2772x1280), `adb logcat -v time *:S S4ep1NX:V SDL:V`: the
  activity starts, `libmain.so` runs SDL_main from the APK's lib/arm64 folder, the config is defaults, then
  "GPU plugin 'xenos' not found at /system/bin/librexgpu-xenos.so", "Failed to load GPU plugin 'xenos'",
  "RunWindowedAppMain returned 1". The game never reaches the renderer.
- Cause: `GetExecutablePath()` reads /proc/self/exe, which on Android is app_process in /system/bin (read-only). The
  loader (`sdk/src/system/gpu_plugin_loader.cpp`) searched only that folder. The APK does carry
  librexgpu-xenos.so next to libmain.so (scripts/android_game_build.sh copies it into jniLibs), so the file was
  there and the lookup missed it.
- Change: on Android the loader first searches the folder of the library that holds the loader code (dladdr on
  FindPluginPath, i.e. the APK's lib/arm64 folder), then falls back to the executable folder as before. Error text
  now names both places. Only the non-Switch branch changed; the Switch static-link path is untouched.
- Checked: the file compiles with clang 20 as C++23 on the host (-fsyntax-only, Linux branch). The Android branch
  (dladdr, dlfcn.h) is not compiled yet: no NDK in this session.
- Next, on Mark's go-ahead: build through the Android workflow, send the new logcat. Expect the next failure to be in
  Vulkan setup on Mali (the app already sets vulkan_dynamic_rendering = false for tile-based GPUs). Check the
  Mali-specific extensions and features the plugin requires against the Poco's driver before blaming the code.

## 2026-11-18: GitHub issue 1 (invisible objects, Mad Gear), test build for 0.5.1

- Reporter's logs (8 runs, release 0.5.0): six ended "Call to invalid or unregistered function at guest address
  0x8210C638"; every skipped draw was "no host shader" (20 shaders, up to 315,000 draws in one run).
- 0x8210C638: a leaf callback with no .pdata, its address built at 0x8210C0BC/0x8210C0C8 (lis/addi two instructions
  apart) and stored in an object. Declared in app/overrides.toml. tools/built_ptr_scan.py (new) plus a data-table sweep
  against the generator's registered functions: no other missing function (the other hits are switch table bases,
  SEH scope records, or data).
- Shaders: Sonic 4 keeps 282 precompiled in data.cpk (NNSTDSHADER/SHADER.AMB 280, DEMO/WORLDMAP/WORLDMAP.AMB 2), 8 in
  default.xex, and compiles 7 itself at boot from HLSL in the image (Prim2D*). 0.5.0 had 112 (97 disc, 8 image, 7 boot);
  the reporter's 20 are all disc shaders. tools/cpk_extract.py and tools/s4_cpk_shaders.py (new) dump every data.cpk
  shader; build_pc.ps1 runs it every build.
- Test build on Mark's PC (fresh C:\S4ep1-nx): 297 shaders (290 + the 7 from a 90 s PC run), deko3d package 297 of 297
  compiled (sha256 1f6b65ef53686630), NRO s4ep1.nro sha256 e3e87d6b24a54639 with app/s4_switch_test.toml and 0.5.0's
  deko3d_shaders.bin. To test: Casino Street 2, Lost Labyrinth 1-3, Mad Gear.
- Still open: on-console shader translation (a Renut-wide project), the Lost Labyrinth Act 3 water report.

## 2026-11-14: kickoff

- Repo made from TFU-nx's tree (`docs/upstream.md`). GPL-3.0 (Mark's OK).
- Extracted Mark's XBLA package (version 1) to `assets\extracted\` on his PC; the "Addon" folder is avatar items, not
  a title update.
- Scanned default.xex (`docs/scan.md`): XDK 2.0.11626 (same as LoS1), CRI File System and Audio, Sega NN assets, and the
  HLSL compiler linked in (theory: run-time shader compiles, to confirm).
- Added `tools/xex_unpack.py` and `tools/xexunpack/` (LZX unpack with the SDK's libmspack).
- robzilla10001/SwitchPorts X360 list checked: no Sonic 4 port exists; ChanseyIsTheBest's XBLA ports and sa2-nx are the
  nearest references.

## 2026-11-14 (evening): first codegen, sweeps, Direct3D match

- Generator (`sdk/out/linux-amd64/Release/rexglue`) built with clang 20 (Ubuntu's clang-20 package) after the SDL3
  X11/XCB development packages were installed.
- Codegen options: the core speed set (x360 CPU step 1) on from the start; non_argument_as_local and its keep list
  (TFU addresses) and TFU's setjmp/longjmp removed (`app/renut_config.toml`). TFU's lists emptied: overrides,
  `config/renut_funcs.toml`, `src/cpu/hot/localized_bulk.txt` (copies in `docs/from-tfu/app-config/`).
- Codegen pass 1: two UnresolvedCalls, both leaves with no .pdata: 0x82186490 (size 0x170, a leaf whose two halves
  branch into each other) and 0x821F42D8 (an 8-byte thunk). Declared in `overrides.toml`. Pass 2: 12,440 functions,
  129 files, 64 MB, 8 s. Code range 0x820C0000-0x824A05DC.
- Pointer sweep: pass 1 accepted 69 of 74, pass 2 none (fixpoint). Gap sweep: 54 of 113, pass 2 none.
  `override_labels_check.py --code 820C0000:824A05DC` flagged 10 (1 SEH scope, 9 epilogue tails): removed.
- `switch_check.py`: 107 switches, 169 indirect; truncated 0, wrong targets 0, missed 0. Four tables with no bound in
  the code (34, 50, 17, 16 cases generated); five odd shapes generated as indirect jumps (0x821545A0, 0x8215B960,
  0x8215C6E0, 0x82417158, 0x82418EC0): watch for "invalid or unregistered function" at those addresses at boot.
- `d3d_match.py` against LoS1's default.xex (Mark's copy, SHA-256 0287bbd8..., the same XDK 11626 but plain D3D9; Sonic 4
  links D3D9LTCG): 22 of 41 named functions at 0.97 to 1.00 (draws, BeginVertices, shader and declaration creation,
  render targets, ring buffer, CBlocker::Check, SynchronizeToPresentationInterval); 19 to check by hand (0.26 to 0.94),
  as LTCG predicts. Full list: to be written into `docs/d3d-map.md` with the Renut work.
- PC build adapted: `tools/win/build_pc.ps1` and `boot_test.ps1` use `assets\extracted` (extracting the XBLA package
  with `tools/stfs_extract.py` if missing); TFU's `tfu_job_idle.cpp` and its `tfu_spin_idle.py` step left out.

## 2026-11-14 (night): Linux build, first cloud boot reaches the title screen

- Mark's first PC configure failed: `app/generated/rexglue.cmake` and three FFmpeg config headers were missing from the
  repo (the tree copy plus `git add -A` skipped files TFU force-tracks). Added (`docs/pitfalls.md`).
- `tools/post_codegen.py` still ran TFU's `tfu_spin_idle.py` (stops at "sub_826B1398 not found"): removed. Mark's PC
  build would have hit it too.
- Linux build (cloud boot tests; Ubuntu 24.04, clang 20, Xvfb, lavapipe): `-march=x86-64-v2` (SSSE3 in the SDK's
  memory.cpp), host glslangValidator (`-DBANJO_GLSLANG_VALIDATOR=/usr/bin/glslangValidator`), `REXGLUE_DUMP_IMAGE`
  set for post_codegen, and the Windows desktop UI (path wizard, keyboard and mouse, PC profiler) gated to `_WIN32` in
  `renut_app.h` (`RENUT_DESKTOP_UI`), with the Switch's no-op keyboard hooks on Linux (`app/CMakeLists.txt`).
- Boot 1 and 2 (emulated GPU, 130-150 s each, no crash): SEGA logo, Sonic Team logo, then the title screen with
  "Press the START button" by about 35 s; the attract loop pans the scene. Audio runs (CRI's render driver client
  registered, SDL frames with data). Screenshots: `out/boot/` (not in git).
- Checked: the inherited hand natives and localized copies (RR6/TFU's) show "ON" in the enhancements line but hook
  nothing: `hand.txt` and both localized lists are empty, `generated/hot` holds no functions.
- Leftover names in the log to rename later: "[tfu] TFU-nx pc build" (build stamp), "rr6_dlc_unlock_keys".

## 2026-11-14 (late): Renut moved to Sonic 4

- TFU's default.xex (Mark's, read-only folder access) translated as the reference; hooks and device layout mapped TFU to
  Sonic 4 (`docs/renut-map.md`): 299 hooks registered, 151 offset lines, 10 guest data constants, the full viewport
  passed by value, GetFunction imports dropped (not linked in Sonic 4), queued.cpp's chunk count 42.
- Tools: `tools/s4_d3d_propagate.py`, `tools/s4_renut_retarget.py`, `tools/s4_device_offsets.py`.
- Compile check with Renut on (Linux): the hook files, d3d_native_state.cpp and queued.cpp clean.
- Renut build check in the cloud (Mark's OK for DXC, 2026-11-14): with the pinned dxc-bin (`12395e36`), the shader dump
  from default.xex (8 containers), XenosRecomp and every generated header built (855 of 855); all 79 app and Renut
  sources pass `-fsyntax-only` with the build's own commands. Windows-only code (D3D12 backend, path wizard) is TFU's,
  unchanged.
- Sweep of other games' code still in the tree: N&B's keyboard/mouse pad mask, N&B's photo hook, banjo's native PM4
  renderer (masseffect_renderer_native) and RR6's DLC unlock are off by default or never registered; widescreen.cpp's
  N&B hooks are compiled out. Inert, to be removed in a cleanup.

## 2026-11-14 (late): first PC play, emulated GPU

- After the path wizard fix: title screen on Mark's PC. New Game crashed: "Call to invalid or unregistered function at
  0x82149FF8": the generator ran 0x82149E30 past its .pdata end and swallowed a function with no .pdata entry (its
  address built by lis/addi at 0x82149C18, 0x82149D30). A scan for every lis/addi address that lands on a .pdata end
  without being a function start found one more (0x8235E920); both declared in overrides.toml (0x82130004 is padding).
- The menu offered "Unlock Full Game": the SDK's license_mask defaulted to 0 (trial). Sonic 4 tests bit 0 of
  XamContentGetLicenseMask's mask (sub_82163E00) and clears its trial flag when set: license_mask now defaults to 1.
  Mark's "Addon" package is avatar items, not a title update; nothing else is needed for the full game.
- Renut run: "Direct3D_CreateDevice: InitializePresentationParameters failed"; 6 shaders captured. Next to look at.

## 2026-11-15: emulated GPU plays; Renut's hooks fitted to Sonic 4's LTCG signatures

- Mark's PC, emulated GPU: title screen, New Game, play. One note: a small save-file prompt at the title screen (an SDK
  dialog, not the 360's look); its scale is to fix later.
- Mark's PC, Renut: black screen. Log: "InitializePresentationParameters: 1920x1080 back 0x00000000 ... depth
  CreateSurface(... 0x00000780) failed": the hook read garbage arguments. Sonic 4's D3D is linked with LTCG, which
  drops arguments that never vary and reorders the rest, so TFU's signatures do not hold even where the code matched.
- Checked each paired hook's argument use in Sonic 4's generated code (which registers it reads, where each goes):
  - CreateDevice is inlined into the NN setup, sub_82494160 takes nothing (the parameters at 0x82505BC8, the device
    holder 0x82586168, behaviour flags 0x0C000001); InitializePresentationParameters (sub_821CF318) takes the device.
  - DrawVertices (device, primitive, count; start 0); DrawIndexedVertices (device, start, count; triangle strip, base 0).
  - Resolve (device, flags, rect, dest, point, colour r8, stencil r10, Z f1; level, slice, parameters 0).
  - SetViewport takes six floats (D3D_SetViewport's form), not a D3DVIEWPORT9 pointer.
  - Present takes nothing: the NN wrapper around the inlined D3D Present; written as a raw hook that keeps the game's
    own parts (a once-only init, its own front-buffer flip mode, the frame-time call after).
  - DrawVerticesUP, BeginVertices, UnlockResource, XGRegisterPixelShader: same as Renut's.
- Adapters in device.cpp, draw.cpp, state.cpp; Linux compile with Renut on: clean.

## 2026-11-15 (morning): Renut boots, runs at 60 fps, black picture

- Mark's PC, Renut, after the LTCG adapters: device created (1920x1080, back and depth surfaces made), title music,
  59.9 fps, no crash. Picture black.
- Log: "game gamma ramp applied ... [0]=0/0/0 [255]=0/0/0": an all-zero ramp, the scan-out multiplies every frame to
  black (TFU's 2026-11-11 symptom, opposite cause). Sonic 4's SetGammaRamp (sub_821B6978) and SetPWLGamma
  (sub_821B6A48) take two arguments, the ramp in r4 (sub_821CF318 calls them with r4 = its local ramp); TFU's
  three-argument hooks read r5. Registrations moved to the two-argument hooks.
- Log: "DRAWS NOT DRAWN: 6367 (no host shader 6367)" in 10 s: Sonic 4 makes its shaders at run time (51 captured to
  out\pc\shader_capture, 45 in this run), none in the build's cache. The next build collects them
  (collect_captured_shaders.cmake, the build folder is out\pc).

## 2026-11-15 (late morning): first picture; tiling hooked; slow motion on both renderers

- Mark's PC, Renut: picture and gameplay, the level loads. The bottom of the screen from row 544 down stays black
  (his screenshot: the HUD, the sky and clouds above, black below). Sonic 4 draws 1920x1080 with predicated tiling;
  its BeginTiling (sub_821C2D30) and EndTiling (sub_821C30D0) were never mapped, so Renut saw only the first tile.
  Found through TileCount (+0x327C). Hooked with their LTCG arguments; the first calls are logged ("[s4] BeginTiling",
  "[s4] EndTiling") so the rects confirm the split.
- The earlier "crash" at the level start was boot_test's 60 s limit ("Still running after 60 s: closed it").
- The game flips its own front buffers (0 D3D Presents between swaps in the diag lines), so TFU's present capture
  (TFU_PRESENT_DIAG) never fired: no pictures from that run.
- Slow motion (about half speed by eye) on the emulated GPU too, so not Renut's. 60 game frames a second, audio at
  full speed. The frame pacer (sub_82488738) sets a 16,667 us deadline from 1.0 * 16666.67 + 0.5 (constants read from
  the image), as on a 360. A log line every 600 Presents compares real time with the guest clock.

## 2026-11-15 (midday): slow motion is not CPU; counting the game's frame pieces on both renderers

- Mark's PC, Renut, 120 s with the PC profiler (banjo_pc_profile_s=30): every thread mostly idle. Main XThread busy
  22-26 % (88 % of that in NtWaitForSingleObject), the busiest game worker 11-14 %, Renut's render thread 8-11 %.
  The guest clock matched real time; 60 Presents a second. So the game waits most of each frame and still moves at
  about half speed: a pacing or timing difference, not throughput. The emulated GPU runs at full speed.
- The main loop (sub_821644F8) calls sub_821647A0 twice a pass, then the Present wrapper. The pacer step
  (sub_82488958) picks its wait from the display refresh (0x824F1390, set at run time) against 60 fps.
- src/s4/s4_speed_diag.cpp: every 10 s on either renderer, the counts of those pieces, D3D's GPU interrupt handler
  (sub_821C65E0) and swap-done callback (sub_821C0770), and the refresh and pacer periods. One run on each renderer
  shows where they differ.

## 2026-11-15 (afternoon): first Switch build prepared (TFU's route)

- Mark: Switch build next. TFU's route, tested on this tree: the NRO built on Mark's PC (tools/win/build_switch.ps1),
  the deko3d shaders made in the cloud.
- Cloud (Mark's OK for SPIRV-Cross and uam): SPIRV-Cross vulkan-sdk-1.4.304.0 and app/thirdparty/uam built with clang
  20 into out/deko3d_tools; zstd's CLI from XenosRecomp's copy (out/zstd_build). Shaders: Mark's renut_shader_dump (80)
  plus his shader_capture (82), 84 in all; early-alpha pass (little 1, unsupported 22), SPIR-V 84, GLSL 84 of 84,
  package out/renut_switch/deko3d_glsl.bin 107 KB (sha256 8f5bb467ea85f7b9). Renut's 27 host shaders for deko3d
  (dxc-linux), 0 failed. Both copied to Mark's out\renut_switch and out\renut_switch_host.
- build_switch.ps1: TFU's tfu_spin_idle step removed, the test folder out\sd\switch\s4ep1-nx, the settings
  app/s4_switch_test.toml (TFU's Switch settings without TFU's forwarder id). NRO title "Sonic the Hedgehog 4:
  Episode I"; the SDK's fallback path /switch/s4ep1-nx/renut.nro.

## 2026-11-15 (afternoon): first Switch NRO; the frame thread is the slow part on Renut

- run_all.cmd on Mark's PC (started by Claude through File Explorer while Mark was away): PC build, two 90 s boot
  tests, Switch build OK in 15 min (renut.nro 32 MB, sha256 91e72a403569b1d1, out\sd\switch\s4ep1-nx).
- Speed counters, 10 s windows at the title: the main loop's pieces 1,200 on both renderers. The frame thread's loop
  (sub_82488B10: pacer step sub_82488958, then sub_8249BAB0, sub_824891C0, sub_82219A00, sub_82496AF0, sub_824960B0,
  sub_8249ECA8) 867-889 steps on the emulated GPU, 152-284 on Renut. D3D's GPU interrupts 3,954-4,808 and swap-done
  callbacks 600 on the emulated GPU, 0 and 0 on Renut. Display refresh 60, pacer periods 833,350 ticks on both.
- Next: wall time per piece of that loop, both renderers.
- Wall time per piece (10 s windows): sub_824891C0 (the controller read, XamInputGetState through sub_82223928) took
  7 ms on the emulated GPU and 7,900-8,500 ms on Renut; every other piece the same on both. Renut's banjo_late_input
  delays the first controller read after each Swap (for games that read input and swap on one thread); Sonic 4 reads
  on its frame thread, so the delay held the game's simulation back.
- Test: Renut, --banjo_late_input=false, no rebuild: frame thread 845-866 steps in 10 s (emulated 875-889), the read
  8.4-8.6 ms. Default now off (banjo_renut_tuning.cpp, app/s4_switch_test.toml). The per-piece timers removed again;
  the per-10 s counts line stays.

## 2026-11-15 (evening): Switch test 1, and the first shipped variant cache

- Switch test 1 (NRO bea12b74f3acc3fe, late input off), handheld, about 2 minutes (Mark closed it): full speed. First
  60 s 87 game frames (boot compiles), then 40.6-59.3 fps, GPU 12.7-17.4 ms a frame in the level. uam compiled 173
  variants on the console (90 ms each); 43 times a draw waited for one, 7.7 s in all: Mark's stutter. The console's
  DKSH cache started empty.
- tools/deko3d_variant_cache.py --generic --list out/pc/pipeline_list.bin (the PC runs' 375 pipelines) --runtime-log
  renut_001.log (109 run-time variants, 52 new): 257 variants, 0 failed, 718 KB, sha256 60e1b7df79d70c88, in 3 s.
  Put in Mark's out\sd\switch\s4ep1-nx\deko3d_shaders.bin. The NRO unchanged.

## 2026-11-15 (evening): Switch test 2: speed-ups in the GPU dips; the pacer rule and the FPS counter

- Test 2 (variant cache 60e1b7df): much less stutter; the display showed 45.6-60.1 new images a second (GPU 11-21 ms a
  frame); Mark saw the game run up to about 1.5x. Frame-thread steps: about 600 in 10 s at 60 fps, 770-874 at 45-50 fps.
- The pacer (sub_82488958, object 0x824F0FA8): it polls the event, then spins until the event (set by the Present
  wrapper's tail, sub_82223E98) or its deadline (+24; the tail's sub_82488738 sets it to now + 16,667 us; the pacer
  moves it on by the period, +32, once passed). So a frame later than 16.7 ms gives a deadline step and then a Present
  step. On a 360 Presents land on refreshes (16.7 / 33.3 ms), which gives 60 steps a second; Renut's land anywhere
  (20 ms: two steps in 20 ms, 100 a second).
- s4_pacer_fix (on): the Present hook counts pacer entries since the last Present; if a deadline step ran since (more
  entries than the Present's own wake gives), it neither sets the event nor moves the deadline. The [s4 speed] line
  counts Presents that woke the frame thread and those held back.
- FPS counter: no game hook ticked a counter for Sonic 4 (TFU's and Katamari's were address hooks), so the overlay was
  empty. Now ticked by the display thread at each refresh with a new image ("Shown"); cpu/gpu lines only if set.
- The GPU dips: Renut's internal heights are a scale of height / 720 (render_scale.h, surfaces.cpp BuildTarget: host
  size = scale.Size(guest size)), made for 1280x720 games. Sonic 4's targets are 1920x1080, so TFU's handheld 540 drew
  them at 1440x810 and docked 720 at the full 1920x1080. s4_switch_test.toml: handheld 360 (960x540), docked 486
  (1296x729). The "Depth target" log line now gives the drawn size too, to confirm.

## 2026-11-15 (night): Switch test 3 read; shaders from the console for the next build

- Test 3 was build a950e242 (pacer fix, before the resolution change): frame-thread steps 600-602 in every 10 s window
  (the fix holds; 0-599 Presents held back a window). Display 48.9-59.8 new images a second. GPU profile in a heavy
  window, mostly at 460.8 MHz: 17.9 ms a frame = 9.8 draws (1920x1080 colour+depth) + 3.2 depth resolves + 2.5
  resolves + 1.6 present and overlays + 0.8 other. CPU total 34 % of 400.
- Special stage: 19,663-26,503 draws in 10 s not drawn, "no host shader": the console met 28 shaders the PC runs never
  captured (8 of them at the title screen). Mark copied them and the console's deko3d_shaders.bin to out\sd_back.
- Rebuilt in the cloud: 112 shaders (early alpha: little 1, unsupported 32), GLSL package 124 KB (772c70372b97181f);
  variant cache from the PC list, renut_001-004's run-time variants and the console's file merged: 367 variants,
  1,040 KB, 0 failed (81ca2d573e44597b). Mark's out\pc\shader_capture now holds the same 112 (two from the cloud dump
  added), so the PC build's shader table matches.

## 2026-11-15 (night): Switch test 4: the resolution change never took effect

- Test 4 (build 0f8625ae, 112 shaders, cache 367 variants): special stage drawn (0 shaders missing, 0 draws dropped);
  no draw waited for a shader compile (24 compiled in the background); frame-thread steps 600-601 in every window.
  Display 48.9-60.1 new images a second, GPU 4.7-20.1 ms a frame at 460.8 MHz, CPU 68-86 % of 400. Title sky still
  white (also on the PC, so not a Switch-only problem).
- The log: "Internal heights: handheld 1280x720" and "Depth target ... drawn at 1920x1080". Two causes: (1) the cvar's
  range is 480-1080, so 360 fell back to the default 720; (2) the internal resolution only applies to frames with the
  game's final composite (banjo_renut_smaa_after_ps, a TFU / N&B hash); Sonic 4 never has one, so every frame drew at
  the display scale, 1x of 1920x1080. TFU's 540 never applied to Sonic 4 either: every Switch test drew 1920x1080.
- Fix: range 360-1080 for both heights; s4_scale_without_composite (on): every frame at the internal resolution, the
  HUD with it. Variant cache merged with the console's file (391 variants, ce2ea77feb11e647).
- Captures (1920x1080 PNGs): a level, the loading screen, the special stage's pause, the zone title card, a black
  frame.

## 2026-11-15 (late night): 0.5.0 work: port menu, cleanup, the title's white sky found

- Switch test 5 (Mark): steady 60 at stock clocks, drawn at 960x540, 583-601 shown frames per 10 s. Plan for 0.5.0
  agreed: cleanup, port menu, the white sky, the save prompt's size, docked check, then release.
- Port menu (`app/src/s4/s4_menu.cpp`, from LoS1-nx): - and + together (F8 on the PC): FPS counter, handheld and docked
  resolution, handheld GPU profile, stick dead zone (`input_stick_deadzone`, new in the Switch input driver, 0 by
  default). Save and close rewrites only its keys in renut.toml. The SDK got LoS1's `AppOverlayOpen` and
  `config_file_path`. XAM message boxes (the save prompt) drawn at 2x.
- Cleanup: S4ep1-nx build stamp and log tags, TFU's job-idle code and tool removed, RR6's DLC hiding off, the speed
  diagnostics trimmed to one `[s4 speed]` line every 10 s.
- White sky, PC runs on Mark's machine (most of them unattended, at his request):
  - Draw log: fog constants sane (colour 0.7/0.95/1, end 500); not the cause.
  - Texture dump and screenshot: the reflection image is right; the main pass loses everything above the horizon.
  - Tile predication: no draw is cut to a tile (`s4_tile_predication_off` made no difference).
  - Frame capture before each resolve (`s4_diag_capture_present`) and resolve trace: the main pass's sky and island
    draws never reach the target. Four of Renut's skip shortcuts off: no change. No scissor: no change. Depth test off:
    the sky appears. So the main pass fails its depth test above the horizon.
  - Cause: between the passes the game draws the reflection's resolved depth back as colour (ps EFB11876797D1652,
    columns swapped by 40, the EDRAM depth layout) into EDRAM its depth target shares. sasrt-nx's EDRAM depth restore
    (`sasrt_renut_depth_restore`) then takes those words as the main pass's depth, and the sky fails against them.
    With it off the title matches Mark's photos of the 360 (`out\logs\round\norestore.png`). Default now off.
  - To check in the next Switch test: levels and special stages still look right with the restore off.

## 2026-11-16: Switch test 6, release 0.5.0

- Test 6 (build a9fd2f3b, Mark): menu opened with - and + (`menu shortcut: F8`), the
  `[menu] in force` line read the toml, resolution drawn at 960x540, `[s4 speed]` 600 pacer steps per 10 s throughout.
  Mark happy with it; release asked for.
- Release: `app/s4_switch_release.toml` (the test settings with the profiler stacks, screenshots, GPU profile and
  main-thread wait log off), the console's `deko3d_shaders.bin` from test 5 (434 variants, a superset of the 391
  shipped), README, `docs/release-notes-0.5.0.md`. GitHub release v0.5.0 with `S4ep1-nx-0.5.0-switch.zip`.

## 2026-11-20: release 1.0

- Mark: played start to finish on 0.5.1 (NRO e3e87d6b...), ready for 1.0. Game code unchanged since 0.5.1.
- 1.0 build (86c76103, Mark's PC): NRO sha256 655ce19a8922...; its NACP read from the file: name "Sonic the Hedgehog 4:
  Episode I", version 1.0.0, a 38,962-byte JPEG icon (Mark's, kept out of git in tools/switch/icon/).
- Zip S4ep1-nx-1.0.0-switch.zip: s4ep1.nro, renut.toml (app/s4_switch_release.toml), deko3d_shaders.bin (0.5.1's,
  581 variants). docs/release-notes-1.0.0.md.
- build_switch.ps1 now writes s4ep1.nro (Mark: never renut.nro); an old renut.nro there moves to FOR DELETION.
