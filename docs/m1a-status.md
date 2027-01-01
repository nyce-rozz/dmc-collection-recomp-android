# M1a — estado: o dmc3.exe traduzido chega à criação do device D3D11
Resultado de `tools/test-m1a.sh` (Linux x86-64, sem os arquivos de dados do jogo): **5/5, `PASS m1a_reaches_d3d11`**.
O jogo roda a inicialização da CRT e a própria inicialização, passa pelo Steam (falso: logado, offline), registra a classe da janela, cria a janela (sem janela de verdade: USER32 falso) e para de propósito em `dxgi!CreateDXGIFactory`, antes de `D3D11CreateDeviceAndSwapChain`. Código de saída 42.
## Números
| | |
|---|---|
| Funções traduzidas | 21.285 (0 erros de tradução) |
| Imports com handler | 222 de 222 |
| Chamadas de import até a parada | 427 |
| Imports distintos chamados | 58 |

## O que o jogo disse (`OutputDebugStringW`)

```
Write failed!
File Not Exist!
SteamAPI_Init() SUCESS
Steam user is logged in
```

"File Not Exist!" e "Write failed!" vêm da falta dos arquivos de dados e da nuvem do Steam (ISteamRemoteStorage devolve 0). O M1b roda com a pasta do jogo de verdade.

## Interfaces do Steam pedidas, e vfuncs chamadas

```
FindOrCreateUserInterface(SteamController008) -> fake object
FindOrCreateUserInterface(STEAMAPPS_INTERFACE_VERSION009) -> fake object
FindOrCreateUserInterface(SteamUtils010) -> fake object
FindOrCreateUserInterface(STEAMREMOTESTORAGE_INTERFACE_VERSION016) -> fake object
FindOrCreateUserInterface(SteamUser023) -> fake object
SteamController008 vfunc 0 called -> 1
STEAMAPPS_INTERFACE_VERSION009 vfunc 4 called -> 94405592010528
SteamUtils010 vfunc 4 called -> 94405590893489
STEAMREMOTESTORAGE_INTERFACE_VERSION016 vfunc 13 called -> 0
STEAMREMOTESTORAGE_INTERFACE_VERSION016 vfunc 0 called -> 0
SteamUser023 vfunc 1 called -> 1
```

## Os 50 primeiros imports distintos, em ordem

1. `KERNEL32.dll!GetSystemTimeAsFileTime`
2. `KERNEL32.dll!GetCurrentThreadId`
3. `KERNEL32.dll!GetCurrentProcessId`
4. `KERNEL32.dll!QueryPerformanceCounter`
5. `api-ms-win-crt-runtime-l1-1-0.dll!_initterm_e`
6. `api-ms-win-crt-runtime-l1-1-0.dll!_set_app_type`
7. `api-ms-win-crt-stdio-l1-1-0.dll!_set_fmode`
8. `api-ms-win-crt-stdio-l1-1-0.dll!__p__commode`
9. `api-ms-win-crt-runtime-l1-1-0.dll!_crt_atexit`
10. `api-ms-win-crt-runtime-l1-1-0.dll!_configure_narrow_argv`
11. `KERNEL32.dll!InitializeSListHead`
12. `api-ms-win-crt-locale-l1-1-0.dll!_configthreadlocale`
13. `api-ms-win-crt-runtime-l1-1-0.dll!_initialize_narrow_environment`
14. `api-ms-win-crt-runtime-l1-1-0.dll!_initterm`
15. `KERNEL32.dll!SetUnhandledExceptionFilter`
16. `api-ms-win-crt-heap-l1-1-0.dll!_set_new_mode`
17. `VCRUNTIME140.dll!memset`
18. `api-ms-win-crt-heap-l1-1-0.dll!malloc`
19. `steam_api64.dll!SteamAPI_RestartAppIfNecessary`
20. `steam_api64.dll!SteamInternal_SteamAPI_Init`
21. `steam_api64.dll!SteamInternal_ContextInit`
22. `steam_api64.dll!SteamAPI_GetHSteamUser`
23. `steam_api64.dll!SteamInternal_FindOrCreateUserInterface`
24. `api-ms-win-crt-string-l1-1-0.dll!strlen`
25. `api-ms-win-crt-string-l1-1-0.dll!strcmp`
26. `VCRUNTIME140.dll!memcmp`
27. `api-ms-win-crt-heap-l1-1-0.dll!realloc`
28. `KERNEL32.dll!OutputDebugStringW`
29. `api-ms-win-crt-heap-l1-1-0.dll!free`
30. `api-ms-win-crt-math-l1-1-0.dll!pow`
31. `KERNEL32.dll!GetStartupInfoW`
32. `api-ms-win-crt-runtime-l1-1-0.dll!_get_narrow_winmain_command_line`
33. `api-ms-win-crt-runtime-l1-1-0.dll!__p___argv`
34. `api-ms-win-crt-runtime-l1-1-0.dll!__p___argc`
35. `KERNEL32.dll!VirtualAlloc`
36. `USER32.dll!FindWindowW`
37. `KERNEL32.dll!GetModuleHandleW`
38. `USER32.dll!LoadIconW`
39. `USER32.dll!LoadCursorW`
40. `USER32.dll!RegisterClassExW`
41. `USER32.dll!MonitorFromWindow`
42. `USER32.dll!GetMonitorInfoW`
43. `USER32.dll!CreateWindowExW`
44. `DINPUT8.dll!DirectInput8Create`
45. `USER32.dll!SetWindowsHookExW`
46. `USER32.dll!ShowWindow`
47. `USER32.dll!UpdateWindow`
48. `USER32.dll!GetForegroundWindow`
49. `KERNEL32.dll!QueryPerformanceFrequency`
50. `KERNEL32.dll!InitializeCriticalSection`

## Chamadas por import

| Import | Chamadas |
|---|---|
| `VCRUNTIME140.dll!memcmp` | 174 |
| `api-ms-win-crt-runtime-l1-1-0.dll!_crt_atexit` | 69 |
| `VCRUNTIME140.dll!memset` | 66 |
| `api-ms-win-crt-string-l1-1-0.dll!strlen` | 28 |
| `steam_api64.dll!SteamInternal_ContextInit` | 7 |
| `api-ms-win-crt-heap-l1-1-0.dll!malloc` | 5 |
| `steam_api64.dll!SteamInternal_FindOrCreateUserInterface` | 5 |
| `api-ms-win-crt-heap-l1-1-0.dll!realloc` | 5 |
| `steam_api64.dll!SteamAPI_GetHSteamUser` | 4 |
| `KERNEL32.dll!OutputDebugStringW` | 4 |
| `api-ms-win-crt-heap-l1-1-0.dll!free` | 4 |
| `api-ms-win-crt-string-l1-1-0.dll!strcmp` | 3 |
| `USER32.dll!FindWindowW` | 3 |
| `KERNEL32.dll!QueryPerformanceCounter` | 2 |
| `steam_api64.dll!SteamAPI_RestartAppIfNecessary` | 2 |
| `steam_api64.dll!SteamInternal_SteamAPI_Init` | 2 |
| `KERNEL32.dll!VirtualAlloc` | 2 |
| `KERNEL32.dll!GetLastError` | 2 |
| `KERNEL32.dll!GetSystemTimeAsFileTime` | 1 |
| `KERNEL32.dll!GetCurrentThreadId` | 1 |
| `KERNEL32.dll!GetCurrentProcessId` | 1 |
| `api-ms-win-crt-runtime-l1-1-0.dll!_initterm_e` | 1 |
| `api-ms-win-crt-runtime-l1-1-0.dll!_set_app_type` | 1 |
| `api-ms-win-crt-stdio-l1-1-0.dll!_set_fmode` | 1 |
| `api-ms-win-crt-stdio-l1-1-0.dll!__p__commode` | 1 |
| `api-ms-win-crt-runtime-l1-1-0.dll!_configure_narrow_argv` | 1 |
| `KERNEL32.dll!InitializeSListHead` | 1 |
| `api-ms-win-crt-locale-l1-1-0.dll!_configthreadlocale` | 1 |
| `api-ms-win-crt-runtime-l1-1-0.dll!_initialize_narrow_environment` | 1 |
| `api-ms-win-crt-runtime-l1-1-0.dll!_initterm` | 1 |
| `KERNEL32.dll!SetUnhandledExceptionFilter` | 1 |
| `api-ms-win-crt-heap-l1-1-0.dll!_set_new_mode` | 1 |
| `api-ms-win-crt-math-l1-1-0.dll!pow` | 1 |
| `KERNEL32.dll!GetStartupInfoW` | 1 |
| `api-ms-win-crt-runtime-l1-1-0.dll!_get_narrow_winmain_command_line` | 1 |
| `api-ms-win-crt-runtime-l1-1-0.dll!__p___argv` | 1 |
| `api-ms-win-crt-runtime-l1-1-0.dll!__p___argc` | 1 |
| `KERNEL32.dll!GetModuleHandleW` | 1 |
| `USER32.dll!LoadIconW` | 1 |
| `USER32.dll!LoadCursorW` | 1 |
| `USER32.dll!RegisterClassExW` | 1 |
| `USER32.dll!MonitorFromWindow` | 1 |
| `USER32.dll!GetMonitorInfoW` | 1 |
| `USER32.dll!CreateWindowExW` | 1 |
| `DINPUT8.dll!DirectInput8Create` | 1 |
| `USER32.dll!SetWindowsHookExW` | 1 |
| `USER32.dll!ShowWindow` | 1 |
| `USER32.dll!UpdateWindow` | 1 |
| `USER32.dll!GetForegroundWindow` | 1 |
| `KERNEL32.dll!QueryPerformanceFrequency` | 1 |
| `KERNEL32.dll!InitializeCriticalSection` | 1 |
| `KERNEL32.dll!GetModuleFileNameA` | 1 |
| `VCRUNTIME140.dll!strrchr` | 1 |
| `api-ms-win-crt-heap-l1-1-0.dll!calloc` | 1 |
| `api-ms-win-crt-string-l1-1-0.dll!_strdup` | 1 |
| `api-ms-win-crt-stdio-l1-1-0.dll!__stdio_common_vsprintf` | 1 |
| `KERNEL32.dll!FindFirstFileA` | 1 |
| `dxgi.dll!CreateDXGIFactory` | 1 |

## Bugs encontrados na primeira execução real (todos com teste)

1. **Loader:** lia o entry point do buffer do arquivo depois de liberá-lo (achado no `gdb`, reproduzido com ASan).
2. **Steam:** as interfaces eram NULL e o jogo as usa num inicializador estático. Agora são objetos falsos cujas vfuncs são *thunks*. `BLoggedOn`, `ISteamController::Init`, o idioma em `ISteamApps` e o país/AppID/idioma em `ISteamUtils` devolvem valores de "logado".
3. **Lifter (`generate64`, patch 0004):** destrutores de atexit no formato `lea rcx, obj; jmp dtor` eram rejeitados como "não é código": `int3` logo após o `jmp`, e a leitura de só 16 bytes, quando três instruções podem ocupar 18.

## O que o M1b herda

- `dxgi!CreateDXGIFactory` é o primeiro import gráfico. A ponte para o DXVK começa nele, não em `D3D11CreateDeviceAndSwapChain`.
- As vtables do DXVK precisam do mesmo mecanismo de *thunks* usado no Steam (`rt_thunk_new`, faixa `0xE6000000`), no sentido inverso: objetos do host vistos pelo guest.
- O USER32 falso guarda o `lpfnWndProc` da classe registrada. O M1b precisa chamá-lo com as mensagens do SDL3.
- Exceções C++ (FH4) continuam fatais. Nenhuma foi lançada até aqui.
