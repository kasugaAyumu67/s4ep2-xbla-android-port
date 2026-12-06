# Cambios (port Android de Sonic 4 XBLA)

Copiar estos archivos encima del repo (rutas relativas a la raíz).

1. app/src/android/s4_app_android.cpp
   - Arregla el error de compilación arm64 de la cadena raw kAndroidBuiltInConfig: `);` pasa a `)";`.
   - Quita DetermineOptimalFrameCap (código muerto: APIs de SDL2 y un cvar que no existe).
2. app/src/android/s4_fps_android.cpp
   - Arregla el #if __ANDROID_API__ >= 30 sin cerrar y define LogThermal() (antes no existía).
   - El registro térmico sigue igual: [thermal] cada 5 s. No cambia ningún ajuste.
3. optimization_analysis.md
   - Corrige el análisis anterior. Ver docs/performance-plan.md.

Retirado respecto a la entrega anterior: la escala térmica del presupuesto de resolución. Solo afectaba al renderer
Renut, que no se compila en Android.

Verificado: comprobación de sintaxis con g++ (C++23) de s4_fps_android.cpp y s4_app_android.cpp, con cabeceras de
Android de stub y sin la ruta de plume. Solo queda PPCImageConfig, que sale del codegen.
No verificado: el APK completo y el comportamiento en el teléfono.
