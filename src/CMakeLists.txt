add_executable(ffmpeg_test
    config.h
    meta/detail/pack/at.hpp
    meta/misc.hpp
    meta/pack.hpp
    meta/list.hpp
    meta/fstr.hpp
    utils/meta.hpp
    utils/smf_selection.hpp
    utils/variant.hpp
    utils/scope_guard.hpp
    utils/spsc_queue.hpp
    ffmpeg/chrono.hpp
    ffmpeg/error.hpp
    ffmpeg/frame.hpp
    decode_context.h
    decode_context.cpp
    frame_convertor.h
    frame_convertor.cpp
    dx11_renderer.h
    dx11_renderer.cpp
    main_preview.h
    main_preview.cpp
    main_window.h
    main_window.cpp
    main.cpp)

#target_precompile_headers(ffmpeg_test
#    PRIVATE
#    pch.h)

target_compile_definitions(ffmpeg_test
    PRIVATE
    __STDC_CONSTANT_MACROS
    WIN32_LEAN_AND_MEAN
    NOMINMAX)

target_link_libraries(ffmpeg_test
    PRIVATE
    Qt::Core
    Qt::Gui
    Qt::Widgets
    ffmpeg::avutil
    ffmpeg::avformat
    ffmpeg::avcodec
    ffmpeg::swscale
    Microsoft.GSL::GSL)

#if (WIN32 AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
#    set(DEBUG_SUFFIX)
#    if (MSVC AND CMAKE_BUILD_TYPE MATCHES "Debug")
#        set(DEBUG_SUFFIX "d")
#    endif ()
#    set(QT_INSTALL_PATH "${CMAKE_PREFIX_PATH}")
#    if (NOT EXISTS "${QT_INSTALL_PATH}/bin")
#        set(QT_INSTALL_PATH "${QT_INSTALL_PATH}/..")
#        if (NOT EXISTS "${QT_INSTALL_PATH}/bin")
#            set(QT_INSTALL_PATH "${QT_INSTALL_PATH}/..")
#        endif ()
#    endif ()
#    if (EXISTS "${QT_INSTALL_PATH}/plugins/platforms/qwindows${DEBUG_SUFFIX}.dll")
#        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
#                COMMAND ${CMAKE_COMMAND} -E make_directory
#                "$<TARGET_FILE_DIR:${PROJECT_NAME}>/plugins/platforms/")
#        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
#                COMMAND ${CMAKE_COMMAND} -E copy
#                "${QT_INSTALL_PATH}/plugins/platforms/qwindows${DEBUG_SUFFIX}.dll"
#                "$<TARGET_FILE_DIR:${PROJECT_NAME}>/plugins/platforms/")
#    endif ()
#    foreach (QT_LIB Core Gui Widgets)
#        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
#                COMMAND ${CMAKE_COMMAND} -E copy
#                "${QT_INSTALL_PATH}/bin/Qt6${QT_LIB}${DEBUG_SUFFIX}.dll"
#                "$<TARGET_FILE_DIR:${PROJECT_NAME}>")
#    endforeach (QT_LIB)
#endif ()
