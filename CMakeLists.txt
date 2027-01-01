cmake_minimum_required(VERSION 3.20)
project(SnapLens VERSION 0.6.0 DESCRIPTION "Windows 多功能工具箱" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
# MSVC 14.51：避免把导入的 Qt 头文件标记为 SYSTEM。
set(CMAKE_NO_SYSTEM_FROM_IMPORTED ON)

# 先确定依赖路径、链接方式和运行库，再创建各模块的目标。
include(cmake/SnapLensOptions.cmake)
include(cmake/SnapLensQt.cmake)
snaplens_find_qt()
include(cmake/SnapLensLogging.cmake)
include(cmake/SnapLensEla.cmake)

include(cmake/SnapLensOcr.cmake)
add_subdirectory(src/translate)
set(CMAKE_MSVC_RUNTIME_LIBRARY "${SNAPLENS_MSVC_RUNTIME}$<$<CONFIG:Debug>:Debug>")
add_library(SnapLensOcr STATIC
    src/ocr/ocr_engine.cpp src/ocr/ocr_engine.h
    src/ocr/language_packs.cpp src/ocr/language_packs.h)
add_library(SnapLens::Ocr ALIAS SnapLensOcr)
target_link_libraries(SnapLensOcr PUBLIC Qt6::Gui PRIVATE SnapLensLogging)
snaplens_link_ocr(SnapLensOcr)

# 编辑模型和物理像素几何不依赖 QWidget、窗口系统或平台服务。
set(SNAPLENS_CAPTURE_CORE)
foreach(unit IN ITEMS editor mark layer_stack rotation_frame text_frame rendering/selection_geometry)
    list(APPEND SNAPLENS_CAPTURE_CORE
        "${PROJECT_SOURCE_DIR}/src/capture/${unit}.cpp"
        "${PROJECT_SOURCE_DIR}/src/capture/${unit}.h")
endforeach()
add_library(SnapLensCaptureCore STATIC ${SNAPLENS_CAPTURE_CORE})
add_library(SnapLens::CaptureCore ALIAS SnapLensCaptureCore)
target_include_directories(SnapLensCaptureCore PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(SnapLensCaptureCore PUBLIC Qt6::Gui)

file(GLOB SNAPLENS_PLATFORM CONFIGURE_DEPENDS src/platform/*.cpp src/platform/*.h)
add_library(SnapLensPlatform STATIC ${SNAPLENS_PLATFORM})
add_library(SnapLens::Platform ALIAS SnapLensPlatform)
target_link_libraries(SnapLensPlatform PUBLIC Qt6::Gui PRIVATE SnapLensLogging dwmapi user32)
if(MSVC)
    foreach(module IN ITEMS SnapLensOcr SnapLensPlatform SnapLensCaptureCore)
        target_compile_options(${module} PRIVATE /utf-8 /W4 /permissive-)
        target_compile_definitions(${module} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endforeach()
endif()

file(GLOB SNAPLENS_SOURCES CONFIGURE_DEPENDS
    src/*.cpp src/*.h src/capture/*.cpp src/capture/*.h
    src/capture/rendering/*.cpp src/capture/rendering/*.h
    src/ui/*.cpp src/ui/*.h
    src/ui/dialogs/*.cpp src/ui/dialogs/*.h
    src/ui/theme/*.cpp src/ui/theme/*.h
    src/ui/styles/*.cpp src/ui/styles/*.h
    src/ui/widgets/*.cpp src/ui/widgets/*.h
    src/ui/settings/*.cpp src/ui/settings/*.h
    src/notify/*.cpp src/notify/*.h)
# 旧向导只供界面回归测试和快照使用。
set(SNAPLENS_WIZARD_SOURCES
    "${PROJECT_SOURCE_DIR}/src/ui/setup_wizard.cpp"
    "${PROJECT_SOURCE_DIR}/src/ui/setup_wizard.h")
list(REMOVE_ITEM SNAPLENS_SOURCES ${SNAPLENS_CAPTURE_CORE} ${SNAPLENS_WIZARD_SOURCES})
qt_add_executable(SnapLens WIN32
    ${SNAPLENS_SOURCES}
    src/ocr/ocr_window.cpp src/ocr/ocr_window.h
    src/translate/ai_catalog.cpp src/translate/ai_catalog.h
    src/translate/ai_request_options.cpp src/translate/ai_model_selector.cpp
    src/translate/translate_window.cpp src/translate/translation_page.cpp
    src/translate/translation_composer.cpp src/translate/translation_composer.h
    src/translate/translation_image_card.cpp src/translate/translation_image_card.h
    src/translate/translation_draft.cpp src/translate/translation_draft.h
    src/translate/translator.cpp
    "${PROJECT_SOURCE_DIR}/resources/resources.qrc"
)

include(cmake/SnapLensTarget.cmake)
snaplens_configure_target(SnapLens)
set(SNAPLENS_APP_MODULES SnapLensLogging SnapLens::Ai SnapLens::Ocr SnapLens::Platform SnapLens::CaptureCore)
target_link_libraries(SnapLens PRIVATE ${SNAPLENS_APP_MODULES})
snaplens_link_qt(SnapLens)

if(SNAPLENS_BUILD_DIAGNOSTICS)
    # 单独生成自检与旧向导的 Qt 元对象，切换开关时不会复用应用的旧 MOC 清单。
    file(GLOB SNAPLENS_DIAGNOSTIC_SOURCES CONFIGURE_DEPENDS src/diagnostics/*.cpp src/diagnostics/*.h)
    add_library(SnapLensDiagnostics OBJECT ${SNAPLENS_DIAGNOSTIC_SOURCES} ${SNAPLENS_WIZARD_SOURCES})
    snaplens_configure_target(SnapLensDiagnostics)
    snaplens_link_qt(SnapLensDiagnostics)
    target_link_libraries(SnapLensDiagnostics PRIVATE ${SNAPLENS_APP_MODULES})
    target_include_directories(SnapLensDiagnostics PRIVATE "${TESSERACT_INCLUDE_DIR}") # JPEG 互操作测试
    target_link_libraries(SnapLens PRIVATE SnapLensDiagnostics)
    set_property(SOURCE src/main.cpp APPEND PROPERTY COMPILE_DEFINITIONS SNAPLENS_BUILD_DIAGNOSTICS)
endif()

# 仅双静态组合会把两份 libjpeg 链进同一 EXE；详见模块及 docs/static-build.md。
if(SNAPLENS_QT_LINKAGE STREQUAL "STATIC" AND SNAPLENS_OCR_LINKAGE STREQUAL "STATIC")
    include(cmake/StaticJpeg.cmake)
    snaplens_configure_static_jpeg(SnapLens)
endif()

include(cmake/SnapLensDeploy.cmake)
snaplens_configure_deploy(SnapLens)

if(SNAPLENS_BUILD_TESTS)
    enable_testing()
    include(cmake/SnapLensTests.cmake)
endif()
