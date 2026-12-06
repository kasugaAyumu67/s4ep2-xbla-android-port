// S4ep2-XBLA: container -> HLSL, sin DXC. Lee cada .bin (contenedor 0x102A11xx) de una carpeta y escribe <nombre>.hlsl.
// Uso: s4_hlsl <carpeta_entrada> <carpeta_salida> <shader_common.h>
#include "shader_recompiler.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;

int main(int argc, char** argv) {
  if (argc < 4) { std::printf("uso: s4_hlsl <entrada> <salida> <shader_common.h>\n"); return 2; }
  std::ifstream inc(argv[3], std::ios::binary);
  std::string include((std::istreambuf_iterator<char>(inc)), std::istreambuf_iterator<char>());
  fs::create_directories(argv[2]);
  int ok = 0, failed = 0, empty = 0;
  for (const auto& e : fs::directory_iterator(argv[1])) {
    if (e.path().extension() != ".bin") continue;
    std::ifstream in(e.path(), std::ios::binary);
    std::vector<char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    try {
      ShaderRecompiler r;
      r.recompile(reinterpret_cast<const uint8_t*>(data.data()), include);
      std::ofstream out(fs::path(argv[2]) / (e.path().stem().string() + ".hlsl"), std::ios::binary);
      out << r.out;
      if (r.out.empty()) ++empty; else ++ok;
    } catch (const std::exception& ex) {
      ++failed;
      std::printf("FALLO %s: %s\n", e.path().filename().c_str(), ex.what());
    }
  }
  std::printf("traducidos %d, vacios %d, fallidos %d\n", ok, empty, failed);
  return failed ? 1 : 0;
}
