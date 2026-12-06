cmake_minimum_required(VERSION 3.24)
project(adr_video VERSION 0.1.0 LANGUAGES CXX)

# Audacity ADR for Audacity 4: a native extension DLL plus its manifest and
# script, packaged as ADR-Video-<version>.mext (drag onto Audacity to install).

set(ADR_QT_DIR "${CMAKE_CURRENT_LIST_DIR}/../qt/6.10.1/msvc2022_64" CACHE PATH
   "Qt headers/libs matching the Qt that Audacity 4 ships (6.10.1, MSVC)")
set(ADR_FFMPEG_DIR "${CMAKE_CURRENT_LIST_DIR}/../ffmpeg/ffmpeg-n8.1-latest-win64-lgpl-shared-8.1"
   CACHE PATH "FFmpeg shared build with bin/, include/ and lib/")
set(ADR_DECODER_DIR "${CMAKE_CURRENT_LIST_DIR}/../mod-adr")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static C++ runtime: Audacity 4 ships an older runtime (14.44) than VS 2026
# builds against, so don't depend on it.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

add_library(adr_video SHARED
   native/AdrWindow.cpp
   native/AdrWindow.h
   native/Beeper.cpp
   native/Beeper.h
   native/Cues.cpp
   native/Cues.h
   native/ExtensionApi.h
   native/ExtensionEntry.cpp
   native/FrameWorker.cpp
   native/FrameWorker.h
   native/GuidePanel.cpp
   native/GuidePanel.h
   native/GuideTrack.cpp
   native/GuideTrack.h
   native/QtBridge.cpp
   native/QtBridge.h
   native/Timecode.cpp
   native/Timecode.h
   native/VideoView.cpp
   native/VideoView.h
   ${ADR_DECODER_DIR}/VideoDecoder.cpp
   ${ADR_DECODER_DIR}/VideoDecoder.h
)
target_include_directories(adr_video PRIVATE
   native
   ${ADR_DECODER_DIR}
   "${ADR_FFMPEG_DIR}/include"
   "${ADR_QT_DIR}/include"
   "${ADR_QT_DIR}/include/QtCore"
   "${ADR_QT_DIR}/include/QtGui"
   "${ADR_QT_DIR}/include/QtQml"
)
target_compile_definitions(adr_video PRIVATE
   UNICODE _UNICODE NOMINMAX QT_NO_DEBUG
   ADR_VERSION="${PROJECT_VERSION}"
)
# Qt 6 requires these with MSVC.
target_compile_options(adr_video PRIVATE /Zc:__cplusplus /permissive- /utf-8)

# Qt: link against the import libraries only. The DLLs are the ones already
# loaded in Audacity's process, so none are shipped.
target_link_libraries(adr_video PRIVATE
   "${ADR_QT_DIR}/lib/Qt6Core.lib"
   "${ADR_QT_DIR}/lib/Qt6Gui.lib"
   "${ADR_QT_DIR}/lib/Qt6Qml.lib"
   user32 gdi32 comdlg32 comctl32 dwmapi uxtheme advapi32 winmm
)

# FFmpeg: the .lib files in the download are MinGW-made; build MSVC import
# libraries from its .def files. The DLLs ship next to adr_video.dll, where
# Audacity's loader finds them.
set(ADR_FFMPEG_LINKED avformat avcodec avutil swscale swresample)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/ffmpeg-implib")
foreach(LIB ${ADR_FFMPEG_LINKED})
   file(GLOB DLL "${ADR_FFMPEG_DIR}/bin/${LIB}-*.dll")
   get_filename_component(DLL_NAME "${DLL}" NAME)
   get_filename_component(DLL_BASE "${DLL}" NAME_WE)
   set(IMPLIB "${CMAKE_CURRENT_BINARY_DIR}/ffmpeg-implib/${LIB}.lib")
   execute_process(
      COMMAND "${CMAKE_AR}" /nologo /machine:x64
         "/def:${ADR_FFMPEG_DIR}/lib/${DLL_BASE}.def" "/name:${DLL_NAME}" "/out:${IMPLIB}"
      RESULT_VARIABLE RESULT)
   if(NOT RESULT EQUAL 0)
      message(FATAL_ERROR "Could not make import library for ${DLL_NAME}")
   endif()
   target_link_libraries(adr_video PRIVATE "${IMPLIB}")
endforeach()

# Assemble the extension folder and the .mext package.
set(STAGE "${CMAKE_CURRENT_BINARY_DIR}/adr-video")
set(NATIVE_DIR "${STAGE}/platform/windows/x86_64")
set(MEXT "${CMAKE_CURRENT_BINARY_DIR}/ADR-Video-${PROJECT_VERSION}.mext")
file(GLOB FFMPEG_RUNTIME
   "${ADR_FFMPEG_DIR}/bin/avformat-*.dll" "${ADR_FFMPEG_DIR}/bin/avcodec-*.dll"
   "${ADR_FFMPEG_DIR}/bin/avutil-*.dll" "${ADR_FFMPEG_DIR}/bin/swscale-*.dll"
   "${ADR_FFMPEG_DIR}/bin/swresample-*.dll")
set(EXTENSION_FILES
   "${CMAKE_CURRENT_LIST_DIR}/extension/manifest.json"
   "${CMAKE_CURRENT_LIST_DIR}/extension/main.js"
   "${CMAKE_CURRENT_LIST_DIR}/LICENSES.txt")
add_custom_command(OUTPUT "${MEXT}"
   DEPENDS adr_video ${EXTENSION_FILES}
   COMMAND ${CMAKE_COMMAND} -E rm -rf "${STAGE}"
   COMMAND ${CMAKE_COMMAND} -E make_directory "${NATIVE_DIR}"
   COMMAND ${CMAKE_COMMAND} -E copy ${EXTENSION_FILES} "${STAGE}/"
   COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:adr_video>" ${FFMPEG_RUNTIME} "${NATIVE_DIR}/"
   COMMAND ${CMAKE_COMMAND} -E copy "${ADR_FFMPEG_DIR}/LICENSE.txt" "${NATIVE_DIR}/FFMPEG-LICENSE.txt"
   COMMAND ${CMAKE_COMMAND} -E rm -f "${MEXT}"
   COMMAND ${CMAKE_COMMAND} -E chdir "${STAGE}"
      ${CMAKE_COMMAND} -E tar cf "${MEXT}" --format=zip .
   COMMENT "Packaging ${MEXT}")
add_custom_target(package ALL DEPENDS "${MEXT}")
