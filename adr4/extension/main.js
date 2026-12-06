// ADR Video: shows or hides the video window.
// All the work happens in the native library (platform/windows/x86_64/adr_video.dll).

function main() {
    const Native = require("MuseApi.Native")
    const lib = Native ? Native.open("adr_video") : null
    if (!lib) {
        api.interactive.error("ADR Video",
            "Could not load adr_video.dll. ADR Video currently works on 64-bit Windows only.")
        return
    }
    lib.dispatch("toggle", [])
}
