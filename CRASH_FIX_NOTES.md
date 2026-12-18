# Crash / Fix Notes

## Sintoma reportado
- Crash / overlay desativado ao iniciar partida.
- Crash / overlay desativado ao abrir a aba `RPC/Acoes` e ao clicar botoes dentro da partida.

## Evidencia no log (`%TEMP%\PUMKIM_internal.log`)
Trechos observados (builds antigas):

```text
[14:17:09.279][ERR] Falha capturada no frame ImGui (#1). Overlay desativado para manter o jogo vivo.
[14:24:47.910][ERR] Falha capturada no frame ImGui (#1). Overlay desativado para manter o jogo vivo.
```

Tambem houve sessoes sem textura carregada quando a DLL foi injetada a partir de pasta sem `assets` (o loader antigo usava DLL no disco):

```text
[WARN] Nao carregou logo: C:\Users\marco\Downloads\PUMKIM\assets\icon_amongus.jpg
[WARN] Nao carregou fundo: C:\Users\marco\Downloads\PUMKIM\assets\background_light.jpg
[INFO] Texturas carregadas: logo=0 bg=0
```

## Causas encontradas e correcoes

### 1) OOB na aba RPC / botoes (causa do "overlay desativado")
- `ui.rpcTargetPlayerIndex` e `ui.rpcShapeshiftTargetIndex` iniciam em `-1` (`state.hpp`), mas a UI indexava `mapIdx[...]` sem clamp de limite inferior.
- Ao abrir a aba RPC (ou quando a lista mudava), o frame ImGui fazia acesso fora de faixa e o guard de frame desativava o overlay.
- Correcao: clamp/bounds em RPC, teleporte, shapeshift, role, sabotagem, portas e voto (`src/ui/menu.cpp`).

### 2) BeginChild/EndChild desalinhado
- `DrawPlayersTab()` podia retornar no caminho "lista vazia" sem fechar `BeginChild` corretamente.
- Correcao: `EndChild()` sempre pareado + clamp de `sortMode` + sort de distancia protegido contra `NaN` (`src/ui/menu.cpp`).

### 3) Risco de crash real no inicio da partida (corruptao por escrita stale)
- `ApplyLocalPatches()` escrevia memoria todo frame sem gate forte de estado.
- Correcao: so aplica em partida `Started`, com player local valido/vivo, e somente quando o toggle esta ligado (`src/game/game_manager.cpp`).

### 4) Chamadas RVA perigosas no tick
- `GetTruePosition` por metodo no tick foi removido; posicao passou a usar leitura direta de `CustomNetworkTransform.lastPosition`.
- `GetPlayerName/GetDefaultOutfit` passaram a usar cache + circuit breaker para evitar spam de chamadas ruins quando RVA/build divergir (`src/game/game_manager.cpp`).

### 5) Hardening de init/assinaturas IL2CPP
- `il2cpp_domain_get/domain_assembly_open/assembly_get_image` passaram a ser protegidos por `safe::Run` (`src/game/il2cpp_resolver.cpp`).
- Chamadas por RVA passaram a incluir `MethodInfo* = nullptr` (slot IL2CPP) (`src/game/signatures.hpp`).
- `Api::ready` virou `std::atomic<bool>`.

### 6) Shutdown / hook / memory safety
- Ordem de shutdown ajustada (desabilita hooks antes de teardown), remove handler VEH no final, guards em WndProc/ResizeBuffers (`src/hooks/dx11_hook.cpp`).
- `mem::Write` valida writability; `ReadPtr` rejeita ponteiro fora do range canonico; `ReadIl2CppStringSafe` limita leitura ao tamanho real (`src/util/memory.hpp`, `src/util/memory.cpp`).

### 7) Deploy / single EXE
- Link estatico MinGW (`-static -static-libgcc -static-libstdc++`) para evitar dependencia de `libstdc++-6.dll`, `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`.
- `PUMKIM.exe` agora embute `PUMKIM_internal.dll` + assets como recurso Win32; loader extrai para `%TEMP%` e injeta no `Among Us.exe` (`CMakeLists.txt`, `cmake/make_dll_rc.cmake`, `src/loader/main.cpp`).

## Validacao feita
- Build Release x64 (MinGW/CMake) OK.
- `objdump -p` confirmou ausencia de dependencias de runtime MinGW no EXE/DLL.
- Teste do single-exe em pasta limpa: extraiu DLL/assets para `%TEMP%` e falhou apenas no "processo nao encontrado" (esperado).
- Injecao real no Among Us: log mostrou `IL2CPP pronto`, `Hooks DX11 instalados`, `ImGui inicializado`, `Texturas carregadas: logo=1 bg=1`.

## Limitacao
- Nao houve validacao visual completa do overlay dentro da partida neste ambiente.
- RVAs/offsets continuam pinados para build 26576233 (`offsets.hpp`); se a versao do Among Us divergir, chamadas por RVA devem ser tratadas como risco.
