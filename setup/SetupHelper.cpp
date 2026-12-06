// Small helper DLL the installer calls (it is never installed). It edits
// Audacity's settings files, which are UTF-8, so that ADR Video is switched
// on without a trip to Audacity's preferences.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

// Export plain names: 32-bit __stdcall would otherwise export
// "_EnableAu3Module@8", which the installer can't find.
#pragma comment(linker, "/EXPORT:EnableAu3Module=_EnableAu3Module@8")
#pragma comment(linker, "/EXPORT:EnableAu4Extension=_EnableAu4Extension@4")

namespace {

std::string ToUtf8(const std::wstring &text)
{
   if (text.empty())
      return {};
   const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), int(text.size()),
                                        nullptr, 0, nullptr, nullptr);
   std::string out(size, '\0');
   WideCharToMultiByte(CP_UTF8, 0, text.c_str(), int(text.size()), out.data(), size,
                       nullptr, nullptr);
   return out;
}

bool ReadFileBytes(const wchar_t *path, std::string &out)
{
   FILE *file = _wfopen(path, L"rb");
   if (!file)
      return false;
   char buffer[65536];
   size_t n;
   while ((n = fread(buffer, 1, sizeof buffer, file)) > 0)
      out.append(buffer, n);
   fclose(file);
   return true;
}

// Writes a temporary file and swaps it in, so a failure can't leave half a file.
bool WriteFileBytes(const std::wstring &path, const std::string &data)
{
   const std::wstring temp = path + L".adr-tmp";
   FILE *file = _wfopen(temp.c_str(), L"wb");
   if (!file)
      return false;
   const bool ok = fwrite(data.data(), 1, data.size(), file) == data.size();
   if (fclose(file) != 0 || !ok) {
      DeleteFileW(temp.c_str());
      return false;
   }
   if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
      DeleteFileW(temp.c_str());
      return false;
   }
   return true;
}

void MakeParentFolder(const std::wstring &path)
{
   const size_t slash = path.find_last_of(L"\\/");
   if (slash == std::wstring::npos)
      return;
   const std::wstring dir = path.substr(0, slash);
   if (GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES) {
      MakeParentFolder(dir);
      CreateDirectoryW(dir.c_str(), nullptr);
   }
}

// An INI-style file as wxFileConfig writes it: [Group] lines and key=value.
struct ConfigFile {
   std::vector<std::string> lines;
   std::string newline = "\r\n";
   bool bom = false;

   void Load(const std::string &data)
   {
      size_t start = 0;
      if (data.compare(0, 3, "\xEF\xBB\xBF") == 0) {
         bom = true;
         start = 3;
      }
      if (data.find("\r\n") == std::string::npos && data.find('\n') != std::string::npos)
         newline = "\n";
      while (start < data.size()) {
         size_t end = data.find('\n', start);
         if (end == std::string::npos)
            end = data.size();
         std::string line = data.substr(start, end - start);
         if (!line.empty() && line.back() == '\r')
            line.pop_back();
         lines.push_back(line);
         start = end + 1;
      }
   }

   std::string Save() const
   {
      std::string out = bom ? "\xEF\xBB\xBF" : "";
      for (const auto &line : lines)
         out += line + newline;
      return out;
   }

   void Set(const std::string &group, const std::string &key, const std::string &value)
   {
      const std::string header = "[" + group + "]";
      size_t i = 0;
      while (i < lines.size() && lines[i] != header)
         ++i;
      if (i == lines.size()) {
         lines.push_back(header);
         lines.push_back(key + "=" + value);
         return;
      }
      size_t last = i; // last entry of the group
      for (size_t j = i + 1; j < lines.size() && (lines[j].empty() || lines[j][0] != '['); ++j) {
         if (lines[j].compare(0, key.size() + 1, key + "=") == 0) {
            lines[j] = key + "=" + value;
            return;
         }
         if (!lines[j].empty())
            last = j;
      }
      lines.insert(lines.begin() + last + 1, key + "=" + value);
   }
};

// The file's modification time as Audacity 3 (wxWidgets) records it: local
// time, daylight saving as on that date, ISO 8601 without a time zone.
bool ModuleDateTime(const wchar_t *path, std::string &out)
{
   WIN32_FILE_ATTRIBUTE_DATA data;
   if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data))
      return false;
   ULARGE_INTEGER ticks;
   ticks.LowPart = data.ftLastWriteTime.dwLowDateTime;
   ticks.HighPart = data.ftLastWriteTime.dwHighDateTime;
   const __time64_t seconds = __time64_t(ticks.QuadPart / 10000000ULL) - 11644473600LL;
   std::tm local{};
   if (_localtime64_s(&local, &seconds) != 0)
      return false;
   char text[32];
   std::snprintf(text, sizeof text, "%04d-%02d-%02dT%02d:%02d:%02d", local.tm_year + 1900,
                 local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
   out = text;
   return true;
}

} // namespace

//! Marks the module as enabled in Audacity 3's audacity.cfg.
//! Returns 0 on success.
extern "C" int __stdcall EnableAu3Module(const wchar_t *cfgPath,
                                                               const wchar_t *dllPath)
{
   std::string date;
   if (!ModuleDateTime(dllPath, date))
      return 1;
   std::string escaped;
   for (char c : ToUtf8(dllPath)) {
      if (c == '\\')
         escaped += "\\\\";
      else
         escaped += c;
   }

   ConfigFile config;
   std::string data;
   if (ReadFileBytes(cfgPath, data))
      config.Load(data);
   else
      MakeParentFolder(cfgPath);

   // Audacity names modules by their file name, lower case.
   config.Set("Module", "mod-adr", "1"); // 1 = enabled
   config.Set("ModulePath", "mod-adr", escaped);
   config.Set("ModuleDateTime", "mod-adr", date);
   return WriteFileBytes(cfgPath, config.Save()) ? 0 : 2;
}

//! Marks the extension as enabled ("Manually" run) in Audacity 4's
//! extensions\config.json. Returns 0 on success.
extern "C" int __stdcall EnableAu4Extension(const wchar_t *configPath)
{
   static const char kEntry[] =
      "{\"actions\":[{\"code\":\"toggle\",\"exec_point\":\"manually\"}],"
      "\"uri\":\"musescore:\\/\\/extensions\\/adr-video\"}";

   std::string data;
   if (!ReadFileBytes(configPath, data)) {
      MakeParentFolder(configPath);
      return WriteFileBytes(configPath, std::string("[") + kEntry + "]") ? 0 : 2;
   }
   // Already listed (enabled or not, the user's choice stands).
   if (data.find("extensions\\/adr-video") != std::string::npos ||
       data.find("extensions/adr-video") != std::string::npos)
      return 0;

   const size_t open = data.find('[');
   if (open == std::string::npos) {
      // Not the expected list; start a fresh one.
      return WriteFileBytes(configPath, std::string("[") + kEntry + "]") ? 0 : 2;
   }
   size_t next = data.find_first_not_of(" \t\r\n", open + 1);
   const bool empty = next == std::string::npos || data[next] == ']';
   data.insert(open + 1, std::string(kEntry) + (empty ? "" : ","));
   return WriteFileBytes(configPath, data) ? 0 : 2;
}
