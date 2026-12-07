# Video (include/plat/video.h, the fork's): the mini player's engine, with
# what each OS ships — no new shared libraries.
#   Linux:   `ffmpeg` on PATH for the picture, plat audio for the sound.
#   Windows: MFPlay (Media Foundation), already linked for plat audio.
#   macOS:   none (the app uses AVKit's player window).
target_sources(plat PRIVATE src/video/video_probe.cpp)
if(WIN32)
    target_sources(plat PRIVATE src/video/video_win32.cpp)
elseif(APPLE)
    target_sources(plat PRIVATE src/video/video_none.cpp)
else()
    target_sources(plat PRIVATE src/video/video_linux.cpp)
endif()
