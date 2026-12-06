#include "Cues.h"

#include <algorithm>
#include <cstdio>
#include <cwctype>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace adr {
namespace {

bool ReadTextFile(const std::wstring &path, std::wstring &text)
{
   FILE *file = _wfopen(path.c_str(), L"rb");
   if (!file)
      return false;
   std::string bytes;
   char buffer[65536];
   size_t n;
   while ((n = fread(buffer, 1, sizeof(buffer), file)) > 0)
      bytes.append(buffer, n);
   fclose(file);

   size_t start = 0;
   if (bytes.size() >= 3 && bytes.compare(0, 3, "\xEF\xBB\xBF") == 0)
      start = 3;
   const char *data = bytes.data() + start;
   const int size = int(bytes.size() - start);
   if (size == 0) {
      text.clear();
      return true;
   }
   // UTF-8 if it is valid UTF-8, otherwise the system code page (old Excel).
   UINT codePage = CP_UTF8;
   int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, size, nullptr, 0);
   if (length == 0) {
      codePage = CP_ACP;
      length = MultiByteToWideChar(CP_ACP, 0, data, size, nullptr, 0);
   }
   text.assign(length, L'\0');
   MultiByteToWideChar(codePage, 0, data, size, text.data(), length);
   return true;
}

std::vector<std::vector<std::wstring>> ParseCsv(const std::wstring &text)
{
   // Tab-separated if the first line has tabs and no commas.
   const std::wstring firstLine = text.substr(0, text.find(L'\n'));
   const wchar_t separator =
      firstLine.find(L'\t') != std::wstring::npos && firstLine.find(L',') == std::wstring::npos
         ? L'\t' : L',';

   std::vector<std::vector<std::wstring>> rows;
   std::vector<std::wstring> row;
   std::wstring field;
   bool quoted = false;
   for (size_t i = 0; i < text.size(); ++i) {
      const wchar_t c = text[i];
      if (quoted) {
         if (c == L'"') {
            if (i + 1 < text.size() && text[i + 1] == L'"') {
               field += L'"';
               ++i;
            }
            else
               quoted = false;
         }
         else
            field += c;
      }
      else if (c == L'"')
         quoted = true;
      else if (c == separator) {
         row.push_back(field);
         field.clear();
      }
      else if (c == L'\n') {
         row.push_back(field);
         rows.push_back(row);
         row.clear();
         field.clear();
      }
      else if (c != L'\r')
         field += c;
   }
   if (!field.empty() || !row.empty()) {
      row.push_back(field);
      rows.push_back(row);
   }
   return rows;
}

std::wstring Trim(const std::wstring &s)
{
   size_t a = 0, b = s.size();
   while (a < b && iswspace(s[a]))
      ++a;
   while (b > a && iswspace(s[b - 1]))
      --b;
   return s.substr(a, b - a);
}

std::wstring Lower(std::wstring s)
{
   for (wchar_t &c : s)
      c = wchar_t(towlower(c));
   return s;
}

int FindColumn(const std::vector<std::wstring> &header,
               std::initializer_list<const wchar_t *> names)
{
   for (const wchar_t *name : names)
      for (size_t i = 0; i < header.size(); ++i)
         if (header[i] == name)
            return int(i);
   return -1;
}

std::wstring Quote(const std::wstring &s)
{
   if (s.find_first_of(L",\"\r\n") == std::wstring::npos)
      return s;
   std::wstring out = L"\"";
   for (wchar_t c : s) {
      if (c == L'"')
         out += L'"';
      out += c;
   }
   return out + L"\"";
}

} // namespace

bool LoadCues(const std::wstring &path, const TimeParser &parseTime,
              std::vector<Cue> &cues, std::wstring &error)
{
   std::wstring text;
   if (!ReadTextFile(path, text)) {
      error = L"Could not read the file.";
      return false;
   }
   const auto rows = ParseCsv(text);
   if (rows.empty()) {
      error = L"The file is empty.";
      return false;
   }

   std::vector<std::wstring> header;
   for (const auto &name : rows[0])
      header.push_back(Lower(Trim(name)));
   const int character = FindColumn(header, { L"character", L"char", L"role", L"name", L"actor" });
   const int line = FindColumn(header, { L"line", L"dialogue", L"dialog", L"text", L"line text", L"script" });
   const int in = FindColumn(header, { L"in", L"tc in", L"timecode in", L"start", L"start tc", L"record in" });
   const int out = FindColumn(header, { L"out", L"tc out", L"timecode out", L"end", L"end tc", L"record out" });
   const int inSeconds = FindColumn(header, { L"in (s)" });
   const int outSeconds = FindColumn(header, { L"out (s)" });
   if (in < 0 && inSeconds < 0) {
      error = L"The first row must be a header with an \"In\" (or \"Start\") column. "
              L"Expected columns: Character, In, Out, Line.";
      return false;
   }

   auto field = [](const std::vector<std::wstring> &row, int column) {
      return column >= 0 && column < int(row.size()) ? Trim(row[column]) : std::wstring();
   };
   auto seconds = [](const std::wstring &s, double &value) {
      wchar_t *end = nullptr;
      value = wcstod(s.c_str(), &end);
      return !s.empty() && end && *end == 0;
   };

   std::vector<Cue> loaded;
   for (size_t r = 1; r < rows.size(); ++r) {
      const auto &row = rows[r];
      Cue cue;
      bool haveIn = seconds(field(row, inSeconds), cue.in);
      if (!haveIn)
         haveIn = parseTime(field(row, in), cue.in);
      if (!haveIn) {
         bool blank = true;
         for (const auto &f : row)
            blank = blank && Trim(f).empty();
         if (blank)
            continue;
         error = L"Row " + std::to_wstring(r + 1) + L": can't read the In time \"" +
                 field(row, in) + L"\".";
         return false;
      }
      bool haveOut = seconds(field(row, outSeconds), cue.out);
      if (!haveOut)
         haveOut = parseTime(field(row, out), cue.out);
      if (!haveOut || cue.out < cue.in)
         cue.out = cue.in + 2.0;
      cue.character = field(row, character);
      cue.line = field(row, line);
      loaded.push_back(cue);
   }
   std::stable_sort(loaded.begin(), loaded.end(),
                    [](const Cue &a, const Cue &b) { return a.in < b.in; });
   cues = std::move(loaded);
   return true;
}

bool SaveCues(const std::wstring &path, const std::vector<Cue> &cues,
              const TimeFormatter &formatTime, std::wstring &error)
{
   std::wstring text = L"Cue,Character,In,Out,Line,In (s),Out (s)\r\n";
   wchar_t number[64];
   for (size_t i = 0; i < cues.size(); ++i) {
      const Cue &c = cues[i];
      text += std::to_wstring(i + 1) + L"," + Quote(c.character) + L"," +
              formatTime(c.in) + L"," + formatTime(c.out) + L"," + Quote(c.line) + L",";
      swprintf(number, 64, L"%.6f,%.6f\r\n", c.in, c.out);
      text += number;
   }

   const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()),
                                        nullptr, 0, nullptr, nullptr);
   std::string bytes = "\xEF\xBB\xBF"; // BOM, so Excel reads it as UTF-8
   const size_t start = bytes.size();
   bytes.resize(start + size);
   WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), bytes.data() + start,
                       size, nullptr, nullptr);

   FILE *file = _wfopen(path.c_str(), L"wb");
   if (!file) {
      error = L"Could not write the file.";
      return false;
   }
   const bool ok = fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
   return (fclose(file) == 0 && ok) || (error = L"Could not write the file.", false);
}

} // namespace adr
