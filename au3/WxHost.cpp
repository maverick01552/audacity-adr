// ADR Video for Audacity 3: the module entry point, the Tools > ADR Video
// menu item, and the host interface (common/Host.h) on Audacity 3's API.
// The window itself is the same Win32 code as the Audacity 4 version.

#include "Host.h"
#include "AdrWindow.h"
#include "FFmpegPreload.h"

#include <memory>
#include <unordered_set>

#include <wx/msgdlg.h>

#include "ActiveProject.h"
#include "AudioIO.h"
#include "BasicUI.h"
#include "CommandContext.h"
#include "MenuRegistry.h"
#include "ModuleConstants.h"
#include "Project.h"
#include "ProjectAudioIO.h"
#include "ProjectFileManager.h"
#include "ProjectHistory.h"
#include "ProjectWindow.h"
#include "ViewInfo.h"
#include "Viewport.h"
#include "WaveTrack.h"

namespace {

// The project whose window ADR Video is attached to.
std::weak_ptr<AudacityProject> sProject;

std::shared_ptr<AudacityProject> Project()
{
   if (auto project = sProject.lock())
      return project;
   return GetActiveProject().lock();
}

void PinThisModule();

void OnToggleAdrVideo(const CommandContext &context)
{
   if (!PreloadFFmpeg()) {
      wxMessageBox(
         wxT("ADR Video could not load FFmpeg.\n")
         wxT("The mod-adr-ffmpeg folder must sit next to mod-adr.dll."),
         wxT("ADR Video"), wxOK | wxICON_ERROR);
      return;
   }
   PinThisModule();
   // A new window attaches to the project it was opened from.
   if (!sProject.lock())
      sProject = context.project.weak_from_this();
   adr::ToggleWindow();
}

using namespace MenuRegistry;
AttachedItem sAttachment{
   Command(wxT("AdrVideo"), XXO("&ADR Video"), OnToggleAdrVideo,
      AlwaysEnabledFlag),
   wxT("Tools")
};

} // namespace

namespace host {

void RunOnGuiThread(void (*fn)())
{
   BasicUI::CallAfter([fn] { fn(); });
}

void *FindMainWindowHandle()
{
   auto project = Project();
   if (!project)
      return nullptr;
   sProject = project;
   auto window = ProjectWindow::Find(project.get());
   return window ? window->GetHWND() : nullptr;
}

bool AttachPlayhead(std::wstring &error)
{
   if (Project())
      return true;
   error = L"No Audacity project is open.";
   return false;
}

double PlayheadSeconds()
{
   auto project = Project();
   if (!project)
      return -1.0;
   // During play or record follow the audio, as the play head does;
   // otherwise the edit cursor (start of the selection).
   if (ProjectAudioIO::Get(*project).IsAudioActive()) {
      const double t = AudioIO::Get()->GetStreamTime();
      if (t != BAD_STREAM_TIME)
         return t;
   }
   return ViewInfo::Get(*project).selectedRegion.t0();
}

bool Seek(double seconds)
{
   auto project = Project();
   if (!project)
      return false;
   if (seconds < 0)
      seconds = 0;
   if (ProjectAudioIO::Get(*project).IsAudioActive()) {
      auto audioIO = AudioIO::Get();
      const double now = audioIO->GetStreamTime();
      if (now != BAD_STREAM_TIME)
         audioIO->SeekStream(seconds - now); // relative to the play position
      return true;
   }
   ViewInfo::Get(*project).selectedRegion.setTimes(seconds, seconds);
   Viewport::Get(*project).ScrollIntoView(seconds);
   return true;
}

bool ImportAudio(const std::wstring &path, double startTime, std::wstring &error)
{
   auto project = Project();
   if (!project) {
      error = L"No Audacity project is open.";
      return false;
   }
   auto &tracks = TrackList::Get(*project);
   std::unordered_set<const Track *> before;
   for (auto track : tracks)
      before.insert(track);

   if (!ProjectFileManager::Get(*project).Import(wxString(path.c_str()))) {
      error = L"Audacity could not import " + path;
      return false;
   }
   // Imports land at 0; move the new track to where the video starts.
   if (startTime > 0) {
      for (auto track : tracks.Any<WaveTrack>())
         if (!before.count(track))
            track->MoveTo(startTime);
      ProjectHistory::Get(*project).ModifyState(true);
   }
   return true;
}

} // namespace host

namespace {
// The window, its hooks and the decoder thread must outlive Audacity
// unloading modules at exit, so keep this DLL loaded until the process ends.
void PinThisModule()
{
   static bool pinned = false;
   if (pinned)
      return;
   pinned = PinModuleOf(reinterpret_cast<const void *>(&PinThisModule));
}
} // namespace

DEFINE_VERSION_CHECK

extern "C" DLL_API int ModuleDispatch(ModuleDispatchTypes type)
{
   if (type == ModuleInitialize)
      PreloadFFmpeg();
   return 1;
}
