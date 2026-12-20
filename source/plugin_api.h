#pragma once
#ifdef TOOLBAG_PLUGIN_EXPORTS
#define TOOLBAG_API __declspec(dllexport)
#else
#define TOOLBAG_API __declspec(dllimport)
#endif

extern "C" {
TOOLBAG_API int __cdecl PluginApiVersion();
TOOLBAG_API int __cdecl PluginInitialize(const wchar_t* path);
TOOLBAG_API int __cdecl PluginSetLanguage(int language);
TOOLBAG_API const char* __cdecl PluginTranslate(const char* text);
TOOLBAG_API int __cdecl PluginAttachFontHooks(void* primary, void* secondary, void* measure);
TOOLBAG_API int __cdecl PluginDisableFontHooks();
TOOLBAG_API int __cdecl PluginHookStatus();
TOOLBAG_API int __cdecl PluginCheckToolbag();
TOOLBAG_API int __cdecl PluginAttachToolbag();
}
