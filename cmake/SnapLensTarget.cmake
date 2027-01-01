# 应用目标的共通编译设置。此模块不选择静态/动态库。
function(snaplens_configure_target target)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/src")
    target_link_libraries(${target} PRIVATE Ela::WidgetTools)

    if(WIN32)
        target_link_libraries(${target} PRIVATE
            d3d11 dxgi user32 kernel32 dwmapi gdi32
            ws2_32 crypt32 wldap32 normaliz advapi32 secur32
            shell32 ole32 oleaut32 shlwapi bcrypt iphlpapi xmllite)
    endif()

    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8 /MP /W4 /permissive- /wd4996)
        target_compile_definitions(${target} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endfunction()
