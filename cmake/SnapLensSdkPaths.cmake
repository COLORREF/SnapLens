# 配置工程和独立运行 PrepareAssets.cmake 时使用同一套 SDK 布局。
include_guard(GLOBAL)
get_filename_component(_default_sdk "${CMAKE_CURRENT_LIST_DIR}/../sdk" ABSOLUTE)
set(SNAPLENS_SDK_ROOT "${_default_sdk}" CACHE PATH "SnapLens 第三方 SDK 根目录")

# 仅缓存用户覆盖的路径。未指定的目录随 SDK 根目录重新计算。
function(snaplens_sdk_path name relative description)
    set(${name} "" CACHE PATH "${description}，留空使用 SDK 根目录下的 ${relative}")
    if(NOT ${name})
        set(${name} "${SNAPLENS_SDK_ROOT}/${relative}" PARENT_SCOPE)
    endif()
endfunction()

set(QT_ROOT "" CACHE PATH "Qt 安装目录，留空读取环境变量 QT_ROOT 或使用默认静态 Qt")
if(NOT QT_ROOT)
    if(NOT "$ENV{QT_ROOT}" STREQUAL "")
        file(TO_CMAKE_PATH "$ENV{QT_ROOT}" QT_ROOT)
    else()
        set(QT_ROOT "${SNAPLENS_SDK_ROOT}/qt-6.11.2-static")
    endif()
endif()
snaplens_sdk_path(TESSERACT_SDK_DIR "tesseract" "OCR SDK 目录")
snaplens_sdk_path(ELA_WIDGETTOOLS_DIR "ElaWidgetTools-upstream/ElaWidgetTools" "ElaWidgetTools 源码目录")
snaplens_sdk_path(SNAPLENS_SPDLOG_DIR "spdlog" "spdlog 1.17.0 源码目录")
