# s4_hlsl: contenedor de shader de Ep. II -> HLSL (sin DXC)

Traductor de un contenedor de shader Xenos (firma 0x102A11xx, el formato que ya trae `data.cpk`) a HLSL.
Usa `shader_recompiler` de XenosRecomp (hedge-dev), sin DirectXShaderCompiler.

Compilar (host Linux, las cabeceras fmt y xxHash vienen de `sdk/thirdparty`):

    g++ -std=c++23 -O1 -include pch_min.h -DFMT_HEADER_ONLY -DXXH_INLINE_ALL \
      -I. -I<sdk>/thirdparty/fmt/include -I<sdk>/thirdparty/xxHash \
      s4_hlsl.cpp shader_recompiler.cpp -o s4_hlsl

Uso:

    ./s4_hlsl <carpeta_con_contenedores.bin> <carpeta_salida> shader_common.h

Prueba (2026-12-06): los 469 contenedores de `NNSTDSHADER/SHADER.AMB` se traducen a HLSL, ninguno vacio ni fallido.
Los contenedores no son datos del juego en git: la carpeta de entrada se llena en local o en CI.

Licencia: XenosRecomp es de hedge-dev (ver LICENSE.XenosRecomp.md).
