// Win32 helpers, kept apart from the wx code so <windows.h> macros cannot collide with it.
#include "FFmpegPreload.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>

bool PreloadFFmpeg()
{
   static int result = -1;
   if (result != -1)
      return result == 1;

   HMODULE self = nullptr;
   GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                      reinterpret_cast<LPCWSTR>(&PreloadFFmpeg), &self);
   wchar_t path[MAX_PATH]{};
   GetModuleFileNameW(self, path, MAX_PATH);
   std::wstring dir(path);
   dir = dir.substr(0, dir.find_last_of(L"\\/") + 1) + L"mod-adr-ffmpeg\\";

   // Dependency order. LOAD_WITH_ALTERED_SEARCH_PATH also resolves each DLL's
   // own dependencies from the same folder.
   const wchar_t *patterns[] = {
      L"avutil-*.dll", L"swresample-*.dll", L"swscale-*.dll",
      L"avcodec-*.dll", L"avformat-*.dll" };

   bool ok = true;
   for (auto pattern : patterns) {
      WIN32_FIND_DATAW found;
      HANDLE h = FindFirstFileW((dir + pattern).c_str(), &found);
      if (h == INVALID_HANDLE_VALUE) { ok = false; continue; }
      FindClose(h);
      if (!LoadLibraryExW((dir + found.cFileName).c_str(), nullptr,
                          LOAD_WITH_ALTERED_SEARCH_PATH))
         ok = false;
   }
   result = ok ? 1 : 0;
   return ok;
}

bool PinModuleOf(const void *address)
{
   HMODULE self = nullptr;
   return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_PIN,
                             static_cast<LPCWSTR>(address), &self) != FALSE;
}
