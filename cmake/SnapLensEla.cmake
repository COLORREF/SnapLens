# ElaWidgetTools d489319. 只构建库，不引入上游示例、安装规则或 DLL。
find_package(Qt6 REQUIRED COMPONENTS WidgetsPrivate PATHS "${QT_ROOT}" NO_DEFAULT_PATH)
set(_ela "${PROJECT_BINARY_DIR}/ela")
file(GLOB_RECURSE _ela_files CONFIGURE_DEPENDS RELATIVE "${ELA_WIDGETTOOLS_DIR}"
    "${ELA_WIDGETTOOLS_DIR}/*.cpp" "${ELA_WIDGETTOOLS_DIR}/*.h"
    "${ELA_WIDGETTOOLS_DIR}/Font/*" "${ELA_WIDGETTOOLS_DIR}/Image/*"
    "${ELA_WIDGETTOOLS_DIR}/ElaWidgetTools.qrc")
# 上游的 STATIC 选项仍保留 dllimport/dllexport。仅在构建副本中取消导出。
include("${CMAKE_CURRENT_LIST_DIR}/ElaNativePainting.cmake")
set(_ela_sources)
foreach(_file IN LISTS _ela_files)
    if(_file STREQUAL "ElaWidgetToolsExport.h")
        configure_file("${CMAKE_CURRENT_LIST_DIR}/ElaStaticExport.h" "${_ela}/${_file}" COPYONLY)
    elseif(_file MATCHES "[.]cpp$")
        # Qt 6.9+ 要求枚举显式转为整数后才能构造 QChar。
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ELA_WIDGETTOOLS_DIR}/${_file}")
        file(READ "${ELA_WIDGETTOOLS_DIR}/${_file}" _source)
        string(REGEX REPLACE "QChar\\(([^()']+(\\(\\))?)\\)" "QChar(ushort(\\1))" _source "${_source}")
        snaplens_ela_native_painting()
        file(CONFIGURE OUTPUT "${_ela}/${_file}" CONTENT "@_source@" @ONLY)
    else()
        configure_file("${ELA_WIDGETTOOLS_DIR}/${_file}" "${_ela}/${_file}" COPYONLY)
    endif()
    if(_file MATCHES "[.](h|cpp|qrc)$")
        list(APPEND _ela_sources "${_ela}/${_file}")
    endif()
endforeach()
add_library(SnapLensEla STATIC ${_ela_sources})
add_library(Ela::WidgetTools ALIAS SnapLensEla)
target_include_directories(SnapLensEla SYSTEM PUBLIC
    "${_ela}" "${_ela}/Development" "${_ela}/Development/Command" "${_ela}/private")
target_link_libraries(SnapLensEla PUBLIC Qt6::Widgets PRIVATE Qt6::WidgetsPrivate d3d11 dxgi)
set_property(TARGET SnapLensEla PROPERTY MSVC_RUNTIME_LIBRARY
    "${SNAPLENS_MSVC_RUNTIME}$<$<CONFIG:Debug>:Debug>")
if(MSVC)
    target_compile_options(SnapLensEla PRIVATE /utf-8 /bigobj)
    target_precompile_headers(SnapLensEla PRIVATE <QtWidgets/QtWidgets>)
endif()
