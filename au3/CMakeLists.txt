#[[
ADR Video for Audacity 3: an Audacity module (mod-adr.dll), built inside an
Audacity 3.7.9 source tree. au3\build.cmd sets that up.
The window and everything ADR is shared with the Audacity 4 version (common/).
]]

file( STRINGS "${CMAKE_CURRENT_LIST_DIR}/../VERSION" ADR_VERSION LIMIT_COUNT 1 )
set_property( DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/../VERSION" )
set( ADR_COMMON_DIR "${CMAKE_CURRENT_LIST_DIR}/../common" )
set( ADR_FFMPEG_DIR
   "${CMAKE_CURRENT_LIST_DIR}/../ffmpeg/ffmpeg-n8.1-latest-win64-lgpl-shared-8.1"
   CACHE PATH "FFmpeg shared build with bin/, include/ and lib/" )

set( SOURCES
   WxHost.cpp
   FFmpegPreload.cpp
   FFmpegPreload.h
)
# Shared with the Audacity 4 version; added after audacity_module, which
# only accepts files from this folder.
set( COMMON_SOURCES
   ${ADR_COMMON_DIR}/AdrWindow.cpp
   ${ADR_COMMON_DIR}/AdrWindow.h
   ${ADR_COMMON_DIR}/Beeper.cpp
   ${ADR_COMMON_DIR}/Beeper.h
   ${ADR_COMMON_DIR}/Cues.cpp
   ${ADR_COMMON_DIR}/Cues.h
   ${ADR_COMMON_DIR}/FrameWorker.cpp
   ${ADR_COMMON_DIR}/FrameWorker.h
   ${ADR_COMMON_DIR}/GuidePanel.cpp
   ${ADR_COMMON_DIR}/GuidePanel.h
   ${ADR_COMMON_DIR}/GuideTrack.cpp
   ${ADR_COMMON_DIR}/GuideTrack.h
   ${ADR_COMMON_DIR}/Host.h
   ${ADR_COMMON_DIR}/Timecode.cpp
   ${ADR_COMMON_DIR}/Timecode.h
   ${ADR_COMMON_DIR}/VideoDecoder.cpp
   ${ADR_COMMON_DIR}/VideoDecoder.h
   ${ADR_COMMON_DIR}/VideoView.cpp
   ${ADR_COMMON_DIR}/VideoView.h
)
set( DEFINES
   PRIVATE
      # Same reason as mod-script-pipe: keep wx from pulling in debug libs.
      wxDEBUG_LEVEL=0
      UNICODE _UNICODE NOMINMAX
      ADR_VERSION="${ADR_VERSION}"
)
set( LIBRARIES
   PRIVATE
      Audacity
      user32 gdi32 comdlg32 comctl32 dwmapi uxtheme advapi32 winmm
)
audacity_module( mod-adr "${SOURCES}" "${LIBRARIES}" "${DEFINES}" "" )
target_sources( mod-adr PRIVATE ${COMMON_SOURCES} )

target_include_directories( mod-adr PRIVATE
   "${CMAKE_CURRENT_LIST_DIR}" "${ADR_COMMON_DIR}" "${ADR_FFMPEG_DIR}/include" )
target_compile_options( mod-adr PRIVATE /utf-8 )

# Link FFmpeg, but delay-load it: Audacity loads mod-adr.dll from a modules
# folder, which Windows does not search for dependencies. PreloadFFmpeg loads
# the DLLs from mod-adr-ffmpeg/ before any FFmpeg call is made.
# The .lib files in the FFmpeg download come from MinGW and MSVC can't
# delay-load through them, so make MSVC import libraries from its .def files.
set( ADR_FFMPEG_LIBS avformat avcodec avutil swscale swresample )
file( MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/ffmpeg-implib" )
foreach( LIB ${ADR_FFMPEG_LIBS} )
   file( GLOB DLL "${ADR_FFMPEG_DIR}/bin/${LIB}-*.dll" )
   get_filename_component( DLL_NAME "${DLL}" NAME )
   get_filename_component( DLL_BASE "${DLL}" NAME_WE )
   set( IMPLIB "${CMAKE_CURRENT_BINARY_DIR}/ffmpeg-implib/${LIB}.lib" )
   execute_process(
      COMMAND "${CMAKE_AR}" /nologo /machine:x64
         "/def:${ADR_FFMPEG_DIR}/lib/${DLL_BASE}.def"
         "/name:${DLL_NAME}" "/out:${IMPLIB}"
      RESULT_VARIABLE RESULT )
   if( NOT RESULT EQUAL 0 )
      message( FATAL_ERROR "mod-adr: could not make import library for ${DLL_NAME}" )
   endif()
   target_link_libraries( mod-adr PRIVATE "${IMPLIB}" )
   target_link_options( mod-adr PRIVATE "/DELAYLOAD:${DLL_NAME}" )

   # Audacity treats every .dll directly in modules/ as a module candidate,
   # but does not look in subfolders.
   add_custom_command( TARGET mod-adr POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory
         "$<TARGET_FILE_DIR:mod-adr>/mod-adr-ffmpeg"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${DLL}"
         "$<TARGET_FILE_DIR:mod-adr>/mod-adr-ffmpeg/" )
endforeach()
target_link_libraries( mod-adr PRIVATE delayimp.lib )

# Release package: ADR-Video-<version>-Audacity3.zip with an installer script.
set( STAGE "${CMAKE_BINARY_DIR}/adr-video-au3" )
set( ZIP "${CMAKE_BINARY_DIR}/ADR-Video-${ADR_VERSION}-Audacity3.zip" )
set( PACKAGE_FILES
   "${CMAKE_CURRENT_LIST_DIR}/package/install.cmd"
   "${CMAKE_CURRENT_LIST_DIR}/package/uninstall.cmd"
   "${CMAKE_CURRENT_LIST_DIR}/package/README.txt" )
add_custom_target( adr-package
   DEPENDS mod-adr ${PACKAGE_FILES}
   COMMAND ${CMAKE_COMMAND} -E rm -rf "${STAGE}" "${ZIP}"
   COMMAND ${CMAKE_COMMAND} -E make_directory "${STAGE}/ADR-Video/mod-adr-ffmpeg"
   COMMAND ${CMAKE_COMMAND} -E copy ${PACKAGE_FILES} "${STAGE}/ADR-Video/"
   COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:mod-adr>" "${STAGE}/ADR-Video/"
   COMMAND ${CMAKE_COMMAND} -E copy_directory
      "$<TARGET_FILE_DIR:mod-adr>/mod-adr-ffmpeg" "${STAGE}/ADR-Video/mod-adr-ffmpeg"
   COMMAND ${CMAKE_COMMAND} -E copy "${ADR_FFMPEG_DIR}/LICENSE.txt"
      "${STAGE}/ADR-Video/mod-adr-ffmpeg/FFMPEG-LICENSE.txt"
   COMMAND ${CMAKE_COMMAND} -E chdir "${STAGE}"
      ${CMAKE_COMMAND} -E tar cf "${ZIP}" --format=zip ADR-Video
   COMMENT "Packaging ${ZIP}" )
