cmake_minimum_required(VERSION 3.19)
project(Snowar_Music_Online VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Svg Network Sql)

qt_standard_project_setup()

set(SNOWAR_SOURCES
    main.cpp
    src/app/Theme.h               src/app/Theme.cpp
    src/app/Icon.h                src/app/Icon.cpp
    src/app/Art.h                 src/app/Art.cpp
    src/core/Song.h
    src/core/AppPaths.h           src/core/AppPaths.cpp
    src/core/WavFile.h            src/core/WavFile.cpp
    src/core/NcmDecoder.h         src/core/NcmDecoder.cpp
    src/core/MediaDecoder.h       src/core/MediaDecoder.cpp
    src/core/MediaImport.h        src/core/MediaImport.cpp
    src/core/LibraryFolderWatcher.h src/core/LibraryFolderWatcher.cpp
    src/core/WaveOutPlayer.h      src/core/WaveOutPlayer.cpp
    src/core/DemoMusic.h          src/core/DemoMusic.cpp
    src/core/Library.h            src/core/Library.cpp
    src/core/PlayerEngine.h       src/core/PlayerEngine.cpp
    src/core/OnlineMusic.h        src/core/OnlineMusic.cpp
    src/core/Lyrics.h             src/core/Lyrics.cpp
    src/core/LyricsService.h      src/core/LyricsService.cpp
    src/ui/IconButton.h           src/ui/IconButton.cpp
    src/ui/SeekSlider.h           src/ui/SeekSlider.cpp
    src/ui/SongListView.h         src/ui/SongListView.cpp
    src/ui/LyricsWidget.h         src/ui/LyricsWidget.cpp
    src/ui/LyricPaint.h           src/ui/LyricPaint.cpp
    src/ui/LyricsFloatWindow.h    src/ui/LyricsFloatWindow.cpp
    src/ui/Cards.h                src/ui/Cards.cpp
    src/ui/ThemePopup.h           src/ui/ThemePopup.cpp
    src/ui/TitleBar.h             src/ui/TitleBar.cpp
    src/ui/SideBar.h              src/ui/SideBar.cpp
    src/ui/PlayerBar.h            src/ui/PlayerBar.cpp
    src/ui/MainWindow.h           src/ui/MainWindow.cpp
    src/ui/pages/RecommendPage.h  src/ui/pages/RecommendPage.cpp
    src/ui/pages/RadioPage.h      src/ui/pages/RadioPage.cpp
    src/ui/pages/MusicHallPage.h  src/ui/pages/MusicHallPage.cpp
    src/ui/pages/LibraryPages.h   src/ui/pages/LibraryPages.cpp
    src/ui/pages/SearchPage.h     src/ui/pages/SearchPage.cpp
    src/ui/pages/PlaylistPage.h   src/ui/pages/PlaylistPage.cpp
    src/ui/pages/LyricsPage.h     src/ui/pages/LyricsPage.cpp
)

qt_add_executable(Snowar_Music_Online
    WIN32
    MACOSX_BUNDLE
    ${SNOWAR_SOURCES}
)

target_include_directories(Snowar_Music_Online PRIVATE
    src
    src/app
    src/core
    src/ui
    src/ui/pages
)

target_link_libraries(Snowar_Music_Online
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Svg
        Qt6::Network
        Qt6::Sql
)

if(WIN32)
    # winmm: waveOut 播放；dwmapi: 窗口圆角；bcrypt: NCM 的 AES 解密；
    # mfplat/mfreadwrite/mfuuid/ole32: Media Foundation 解码 MP3/FLAC/M4A 等
    target_link_libraries(Snowar_Music_Online PRIVATE winmm dwmapi bcrypt mfplat mfreadwrite mfuuid ole32)
endif()

# 源码统一 UTF-8，保证中文字符串在 MinGW / MSVC 下都正确
if(MSVC)
    target_compile_options(Snowar_Music_Online PRIVATE /utf-8)
else()
    target_compile_options(Snowar_Music_Online PRIVATE -finput-charset=UTF-8 -fexec-charset=UTF-8)
endif()

install(TARGETS Snowar_Music_Online
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET Snowar_Music_Online
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})

# 可选：解码器自测控制台程序（NCM 往返 + MP3/NCM 解码 + WAV/异常用例），默认不构建
# 构建：cmake -S . -B build-tests -G Ninja -DSNOWAR_BUILD_TESTS=ON && cmake --build build-tests
# 运行：build-tests/Snowar_DecoderSelftest.exe "<任意 mp3 文件路径>"
option(SNOWAR_BUILD_TESTS "Build decoder self-test executable" OFF)
if(SNOWAR_BUILD_TESTS)
    qt_add_executable(Snowar_DecoderSelftest
        tests/decoder_selftest.cpp
        src/core/NcmDecoder.cpp
        src/core/NcmDecoder.h
        src/core/MediaDecoder.cpp
        src/core/MediaDecoder.h
        src/core/WavFile.cpp
        src/core/WavFile.h
    )
    target_include_directories(Snowar_DecoderSelftest PRIVATE src src/core)
    target_link_libraries(Snowar_DecoderSelftest PRIVATE Qt6::Core)
    if(WIN32)
        target_link_libraries(Snowar_DecoderSelftest PRIVATE bcrypt mfplat mfreadwrite mfuuid ole32)
    endif()
    if(MSVC)
        target_compile_options(Snowar_DecoderSelftest PRIVATE /utf-8)
    else()
        target_compile_options(Snowar_DecoderSelftest PRIVATE -finput-charset=UTF-8 -fexec-charset=UTF-8)
    endif()

    # 歌词解析自测（经典 LRC / 网易云 JSON 混排 / offset / 同目录 .lrc 加载）
    qt_add_executable(Snowar_LyricsSelftest
        tests/lyrics_selftest.cpp
        src/core/Lyrics.cpp
        src/core/Lyrics.h
        src/core/Song.h
    )
    target_include_directories(Snowar_LyricsSelftest PRIVATE src src/core)
    target_link_libraries(Snowar_LyricsSelftest PRIVATE Qt6::Core)
    if(MSVC)
        target_compile_options(Snowar_LyricsSelftest PRIVATE /utf-8)
    else()
        target_compile_options(Snowar_LyricsSelftest PRIVATE -finput-charset=UTF-8 -fexec-charset=UTF-8)
    endif()

    # 本地导入自测（文件名解析 / 文件夹收集 / 导入曲库 / 跳过已有 / 真实 MP3 与 NCM）
    qt_add_executable(Snowar_ImportSelftest
        tests/import_selftest.cpp
        src/core/AppPaths.cpp
        src/core/AppPaths.h
        src/core/MediaImport.cpp
        src/core/MediaImport.h
        src/core/MediaDecoder.cpp
        src/core/MediaDecoder.h
        src/core/NcmDecoder.cpp
        src/core/NcmDecoder.h
        src/core/WavFile.cpp
        src/core/WavFile.h
        src/core/Library.cpp
        src/core/Library.h
        src/core/Lyrics.cpp
        src/core/Lyrics.h
        src/core/Song.h
    )
    target_include_directories(Snowar_ImportSelftest PRIVATE src src/core)
    target_link_libraries(Snowar_ImportSelftest PRIVATE Qt6::Core Qt6::Gui Qt6::Sql)
    if(WIN32)
        target_link_libraries(Snowar_ImportSelftest PRIVATE bcrypt mfplat mfreadwrite mfuuid ole32)
    endif()
    if(MSVC)
        target_compile_options(Snowar_ImportSelftest PRIVATE /utf-8)
    else()
        target_compile_options(Snowar_ImportSelftest PRIVATE -finput-charset=UTF-8 -fexec-charset=UTF-8)
    endif()
    qt_add_executable(Snowar_ThemeSelftest
        tests/theme_selftest.cpp
        src/app/Theme.cpp
        src/app/Theme.h
        src/core/AppPaths.cpp
        src/core/AppPaths.h
    )
    target_include_directories(Snowar_ThemeSelftest PRIVATE src src/app src/core)
    target_link_libraries(Snowar_ThemeSelftest PRIVATE Qt6::Core Qt6::Gui Qt6::Sql)
    if(MSVC)
        target_compile_options(Snowar_ThemeSelftest PRIVATE /utf-8)
    else()
        target_compile_options(Snowar_ThemeSelftest PRIVATE -finput-charset=UTF-8 -fexec-charset=UTF-8)
    endif()
    # 联机版在线音乐网络链路自测（需联网）
    qt_add_executable(Snowar_OnlineSelftest
        tests/online_selftest.cpp
        src/core/OnlineMusic.cpp
        src/core/OnlineMusic.h
        src/core/AppPaths.cpp
        src/core/AppPaths.h
        src/core/MediaDecoder.cpp
        src/core/MediaDecoder.h
        src/core/NcmDecoder.cpp
        src/core/NcmDecoder.h
        src/core/WavFile.cpp
        src/core/WavFile.h
        src/core/Song.h
    )
    target_include_directories(Snowar_OnlineSelftest PRIVATE src src/app src/core)
    target_link_libraries(Snowar_OnlineSelftest PRIVATE Qt6::Core Qt6::Gui Qt6::Sql Qt6::Network)
    if(WIN32)
        target_link_libraries(Snowar_OnlineSelftest PRIVATE bcrypt mfplat mfreadwrite mfuuid ole32)
    endif()
    if(MSVC)
        target_compile_options(Snowar_OnlineSelftest PRIVATE /utf-8)
    else()
        target_compile_options(Snowar_OnlineSelftest PRIVATE -finput-charset=UTF-8 -fexec-charset=UTF-8)
    endif()

endif()
