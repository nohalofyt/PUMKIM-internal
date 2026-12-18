# PUMKIM internal (Among Us)

Build interno (DLL) para Among Us (IL2CPP, x64) com ImGui + MinHook.

## Build (Windows, MinGW/WinLibs)

```powershell
cmake -S . -B build-mingw -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build-mingw -j 4
```

Saida: `build-mingw/libPUMKIM_internal.dll`

## Notas
- Offsets/RVAs em `src/game/offsets.hpp` (build 26576233 / `Among Us.exe` x64 / `GameAssembly.dll`).
- Log: `%TEMP%/PUMKIM_internal.log`.
- Teclas: `INSERT` abre/fecha menu, `END` descarrega a DLL.
