/* Steam (offline), FMOD (mudo), Media Foundation (sem vídeo), XInput/DirectInput (sem controle),
 * XAudio2, COM/BSTR, SHELL32 e o ponto de parada do M1a em D3D11/DXGI. GPL-3.0 */
#define _GNU_SOURCE
#include "hle_all.h"
#include <stdio.h>
#include <stdlib.h>

#define PTR(p) ((uint64_t)(uintptr_t)(p))
#define CS(p) ((const char *)(uintptr_t)(p))
#define E_FAIL 0x80004005u
#define E_NOTIMPL 0x80004001u

/* ---- steam_api64: logado, offline ---- */
#define ST "steam_api64.dll"
static void h_SteamAPI_RestartAppIfNecessary(CPU *c) { RET(0); }
static void h_SteamInternal_SteamAPI_Init(CPU *c) { if (ARG(1)) wr8(ARG(1), 0); RET(0); }   /* k_ESteamAPIInitResult_OK */
static void h_SteamAPI_Shutdown(CPU *c) { (void)c; }
static void h_SteamAPI_GetHSteamUser(CPU *c) { RET(1); }
static void h_SteamInternal_FindOrCreateUserInterface(CPU *c)
{
    const char *v = ARG(1) ? CS(ARG(1)) : "(null)";
    fprintf(stderr, "steam: FindOrCreateUserInterface(%s) -> fake object\n", v);
    if (!strncmp(v, "SteamUser", 9)) rt_fake_set_return(v, 1, 1);   /* ISteamUser::BLoggedOn: logado (offline) */
    if (!strncmp(v, "SteamController", 15)) rt_fake_set_return(v, 0, 1);   /* ISteamController::Init: o jogo sai se falhar */
    if (!strncmp(v, "STEAMAPPS_INTERFACE_VERSION", 27)) {                /* ISteamApps (009) */
        static char lang[32];
        snprintf(lang, sizeof lang, "%s", getenv("DMC3_LANGUAGE") ? getenv("DMC3_LANGUAGE") : "english");
        rt_fake_set_return(v, 0, 1);                                     /* BIsSubscribed */
        rt_fake_set_return(v, 4, PTR(lang));                             /* GetCurrentGameLanguage */
        rt_fake_set_return(v, 5, PTR(lang));                             /* GetAvailableGameLanguages */
        rt_fake_set_return(v, 6, 1);                                     /* BIsSubscribedApp */
    }
    if (!strncmp(v, "SteamUtils", 10)) {                                 /* ISteamUtils (010) */
        static char country[] = "US", ui[32];
        snprintf(ui, sizeof ui, "%s", getenv("DMC3_LANGUAGE") ? getenv("DMC3_LANGUAGE") : "english");
        rt_fake_set_return(v, 2, 1);                                     /* GetConnectedUniverse: público */
        rt_fake_set_return(v, 4, PTR(country));                          /* GetIPCountry */
        rt_fake_set_return(v, 8, 631510);                                /* GetAppID: DMC HD Collection */
        rt_fake_set_return(v, 22, PTR(ui));                              /* GetSteamUILanguage */
    }
    RET(rt_fake_object(v, 128));
}
/* { void (*init)(ctx*); uintptr_t counter; ctx } : chama init (código do guest) na primeira vez */
static void h_SteamInternal_ContextInit(CPU *c)
{
    uint64_t d = ARG(0);
    if (rd64(d + 8) != 1) { wr64(d + 8, 1); uint64_t ctx = d + 16; rt_call_guest(c, rd64(d), 1, &ctx); }
    RET(d + 16);
}

/* ---- FMOD: tudo FMOD_OK, handles falsos (userdata em +0) ---- */
#define FM "fmod64.dll"
#define FS "fmodstudio64.dll"
static uint64_t handle(void) { return PTR(calloc(1, 64)); }
static void out_handle(uint64_t pp) { if (pp) wr64(pp, handle()); }
#define OK(name) static void h_##name(CPU *c) { RET(0); }
OK(FMOD_Sound_Release) OK(FMOD_System_SetReverbProperties) OK(FMOD_Memory_Initialize) OK(FMOD_Debug_Initialize)
OK(FMOD_Sound_SetLoopCount) OK(FMOD_Channel_Stop) OK(FMOD_Channel_SetPaused) OK(FMOD_Channel_SetVolume)
OK(FMOD_Channel_SetPan) OK(FMOD_Channel_SetFrequency) OK(FMOD_Channel_SetPriority) OK(FMOD_Channel_SetChannelGroup)
OK(FMOD_Channel_SetLoopPoints) OK(FMOD_ChannelGroup_Stop) OK(FMOD_ChannelGroup_SetPaused) OK(FMOD_ChannelGroup_SetVolume)
OK(FMOD_System_SetSoftwareChannels) OK(FMOD_System_GetAdvancedSettings) OK(FMOD_System_Update)
OK(FMOD_System_SetStreamBufferSize) OK(FMOD_Studio_System_Initialize)
static void h_FMOD_Sound_SetUserData(CPU *c) { wr64(ARG(0), ARG(1)); RET(0); }
static void h_FMOD_Sound_GetUserData(CPU *c) { wr64(ARG(1), rd64(ARG(0))); RET(0); }
static void h_FMOD_Sound_GetOpenState(CPU *c) { for (int i = 1; i <= 4; i++) if (ARG(i)) wr32(ARG(i), 0); RET(0); }
static void h_FMOD_Channel_GetPaused(CPU *c) { if (ARG(1)) wr32(ARG(1), 0); RET(0); }
static void h_FMOD_System_GetMasterChannelGroup(CPU *c)
{
    if (!rd64(ARG(0) + 8)) wr64(ARG(0) + 8, handle());
    wr64(ARG(1), rd64(ARG(0) + 8)); RET(0);
}
static void h_FMOD_System_CreateChannelGroup(CPU *c) { out_handle(ARG(2)); RET(0); }
static void h_FMOD_ChannelGroup_AddGroup(CPU *c) { out_handle(ARG(3)); RET(0); }
static void h_FMOD_System_PlaySound(CPU *c) { out_handle(ARG(4)); RET(0); }
static void h_FMOD_System_CreateSound(CPU *c) { out_handle(ARG(4)); RET(0); }
static void h_FMOD_System_CreateStream(CPU *c) { out_handle(ARG(4)); RET(0); }
static void h_FMOD_System_RegisterCodec(CPU *c) { if (ARG(2)) wr32(ARG(2), 1); RET(0); }
static void h_FMOD_System_GetVersion(CPU *c) { wr32(ARG(1), 0x00011000u); RET(0); }   /* 1.10.00; o jogo não compara */
static void h_FMOD_Studio_System_Create(CPU *c) { out_handle(ARG(0)); RET(0); }
static void h_FMOD_Studio_System_GetLowLevelSystem(CPU *c)
{
    if (!rd64(ARG(0) + 8)) wr64(ARG(0) + 8, handle());
    wr64(ARG(1), rd64(ARG(0) + 8)); RET(0);
}

/* ---- Media Foundation: sem vídeo no M1 ---- */
static void h_MFStartup(CPU *c) { RET(0); }
static void h_MFShutdown(CPU *c) { RET(0); }
static void h_MFCreateSourceReaderFromURL(CPU *c) { if (ARG(2)) wr64(ARG(2), 0); RET(0xC00D36C4u); } /* MF_E_UNSUPPORTED_BYTESTREAM_TYPE */
static void h_MFTEnum(CPU *c) { RET(E_NOTIMPL); }
static void h_MFCreateSample(CPU *c) { if (ARG(0)) wr64(ARG(0), 0); RET(E_NOTIMPL); }
static void h_MFCreateMemoryBuffer(CPU *c) { if (ARG(1)) wr64(ARG(1), 0); RET(E_NOTIMPL); }
static void h_MFCreateMediaType(CPU *c) { if (ARG(0)) wr64(ARG(0), 0); RET(E_NOTIMPL); }
static void h_MFllMulDiv(CPU *c)
{
    __int128 r = ((__int128)(int64_t)ARG(0) * (int64_t)ARG(1) + (int64_t)ARG(3)) / (int64_t)ARG(2);
    RET((uint64_t)(int64_t)r);
}

/* ---- entrada: nenhum controle no M1a ---- */
static void h_XInputGetState(CPU *c) { RET(1167); }       /* ERROR_DEVICE_NOT_CONNECTED */
static void h_XInputSetState(CPU *c) { RET(1167); }
static void h_DirectInput8Create(CPU *c) { if (ARG(3)) wr64(ARG(3), 0); RET(E_FAIL); }
static void h_XAudio2Create(CPU *c) { if (ARG(0)) wr64(ARG(0), 0); RET(E_FAIL); }

/* ---- COM e BSTR ---- */
static void h_CoInitializeEx(CPU *c) { RET(0); }
static void h_CoUninitialize(CPU *c) { (void)c; }
static void h_CoTaskMemFree(CPU *c) { (void)c; }          /* nada nosso foi alocado com CoTaskMemAlloc */
static void h_CoCreateInstance(CPU *c)
{
    const uint8_t *g = (const uint8_t *)(uintptr_t)ARG(0);
    fprintf(stderr, "ole32: CoCreateInstance {%08x-%04x-%04x-...} -> REGDB_E_CLASSNOTREG\n",
            *(const uint32_t *)g, *(const uint16_t *)(g + 4), *(const uint16_t *)(g + 6));
    if (ARG(4)) wr64(ARG(4), 0);
    RET(0x80040154u);
}
static void h_SysAllocString(CPU *c)
{
    if (!ARG(0)) { RET(0); return; }
    uint32_t n = (uint32_t)rt_u16len(ARG(0)) * 2;
    uint8_t *b = malloc(4 + n + 2);
    memcpy(b, &n, 4); memcpy(b + 4, (void *)(uintptr_t)ARG(0), n); b[4 + n] = b[5 + n] = 0;
    RET(PTR(b + 4));
}
static void h_SysFreeString(CPU *c) { if (ARG(0)) free((void *)(uintptr_t)(ARG(0) - 4)); }

/* ---- SHELL32: pasta de saves ---- */
static void h_SHGetFolderPathW(CPU *c) { rt_utf8_to_u16("C:\\DMC3\\save", ARG(4), 260); RET(0); }

void rt_register_middleware(void)
{
    REG(ST, SteamAPI_RestartAppIfNecessary); REG(ST, SteamInternal_SteamAPI_Init); REG(ST, SteamAPI_Shutdown);
    REG(ST, SteamAPI_GetHSteamUser); REG(ST, SteamInternal_FindOrCreateUserInterface); REG(ST, SteamInternal_ContextInit);
    REG(FM, FMOD_Sound_Release); REG(FM, FMOD_System_SetReverbProperties); REG(FM, FMOD_Memory_Initialize);
    REG(FM, FMOD_Debug_Initialize); REG(FM, FMOD_Sound_SetLoopCount); REG(FM, FMOD_Channel_Stop);
    REG(FM, FMOD_Channel_SetPaused); REG(FM, FMOD_Channel_SetVolume); REG(FM, FMOD_Channel_SetPan);
    REG(FM, FMOD_Channel_SetFrequency); REG(FM, FMOD_Channel_SetPriority); REG(FM, FMOD_Channel_SetChannelGroup);
    REG(FM, FMOD_Channel_SetLoopPoints); REG(FM, FMOD_ChannelGroup_Stop); REG(FM, FMOD_ChannelGroup_SetPaused);
    REG(FM, FMOD_ChannelGroup_SetVolume); REG(FM, FMOD_System_SetSoftwareChannels);
    REG(FM, FMOD_System_GetAdvancedSettings); REG(FM, FMOD_System_Update); REG(FM, FMOD_System_SetStreamBufferSize);
    REG(FM, FMOD_Sound_SetUserData); REG(FM, FMOD_Sound_GetUserData); REG(FM, FMOD_Sound_GetOpenState);
    REG(FM, FMOD_Channel_GetPaused); REG(FM, FMOD_System_GetMasterChannelGroup); REG(FM, FMOD_System_CreateChannelGroup);
    REG(FM, FMOD_ChannelGroup_AddGroup); REG(FM, FMOD_System_PlaySound); REG(FM, FMOD_System_CreateSound);
    REG(FM, FMOD_System_CreateStream); REG(FM, FMOD_System_RegisterCodec); REG(FM, FMOD_System_GetVersion);
    REG(FS, FMOD_Studio_System_Create); REG(FS, FMOD_Studio_System_GetLowLevelSystem); REG(FS, FMOD_Studio_System_Initialize);
    REG("MFPlat.DLL", MFStartup); REG("MFPlat.DLL", MFShutdown); REG("MFPlat.DLL", MFTEnum);
    REG("MFPlat.DLL", MFCreateSample); REG("MFPlat.DLL", MFCreateMemoryBuffer); REG("MFPlat.DLL", MFCreateMediaType);
    REG("MFPlat.DLL", MFllMulDiv); REG("MFReadWrite.dll", MFCreateSourceReaderFromURL);
    REG("XINPUT9_1_0.dll", XInputGetState); REG("XINPUT9_1_0.dll", XInputSetState);
    REG("DINPUT8.dll", DirectInput8Create);
    rt_hle_register("XAudio2_9.dll", "#1", h_XAudio2Create);
    REG("ole32.dll", CoInitializeEx); REG("ole32.dll", CoUninitialize); REG("ole32.dll", CoTaskMemFree);
    REG("ole32.dll", CoCreateInstance); REG("OLEAUT32.dll", SysAllocString); REG("OLEAUT32.dll", SysFreeString);
    rt_hle_register("OLEAUT32.dll", "#2", h_SysAllocString);   /* importados por ordinal */
    rt_hle_register("OLEAUT32.dll", "#6", h_SysFreeString);
    REG("SHELL32.dll", SHGetFolderPathW);
    rt_hle_stop("d3d11.dll", "D3D11CreateDeviceAndSwapChain", 42);
    rt_hle_stop("dxgi.dll", "CreateDXGIFactory", 42);
}
