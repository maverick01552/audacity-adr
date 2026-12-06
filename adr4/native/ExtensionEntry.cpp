// Entry point Audacity 4 calls (via the extension's main.js).

#include "ExtensionApi.h"

#include <cstring>

#include "AdrWindow.h"
#include "QtBridge.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {
// Audacity frees the native library when the script that loaded it ends,
// but our window, hooks and decoder thread must outlive that call.
void PinThisDll()
{
   static bool pinned = false;
   if (pinned)
      return;
   HMODULE self = nullptr;
   pinned = GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                  GET_MODULE_HANDLE_EX_FLAG_PIN,
                               reinterpret_cast<LPCWSTR>(&PinThisDll), &self);
}
} // namespace

extern "C" int32_t extension_dispatch_v0(const char *call, const ext_value *,
                                         uint32_t, ext_value *result)
{
   if (result)
      result->type = EXT_VALUE_NONE;
   if (!call)
      return EXT_STATUS_INVALID_ARGUMENT;

   if (std::strcmp(call, "toggle") == 0) {
      PinThisDll();
      // Run on the GUI thread once the menu action has finished.
      qtbridge::RunOnGuiThread(&adr::ToggleWindow);
      return EXT_STATUS_OK;
   }
   if (std::strcmp(call, "version") == 0) {
      if (result) {
         result->type = EXT_VALUE_STRING;
         result->as_string = ADR_VERSION;
      }
      return EXT_STATUS_OK;
   }
   return EXT_STATUS_UNKNOWN_CALL;
}
