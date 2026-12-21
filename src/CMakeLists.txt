cmake_path(SET rmlkit_ui_dir NORMALIZE "${CMAKE_CURRENT_SOURCE_DIR}/../ui")
file(GLOB_RECURSE rmlkit_sources CONFIGURE_DEPENDS RmlKit/*.cpp)
#! rmlkit_add_app adds the resource reader with the index of the app's resources.
list(FILTER rmlkit_sources EXCLUDE REGEX "/EmbeddedResourcesDesktop\\.cpp$")
list(FILTER rmlkit_sources EXCLUDE REGEX "/Rpc/(Server|Password|Http|BlobServer)\\.cpp$")
if(PLATFORM_WEB)
    list(FILTER rmlkit_sources EXCLUDE REGEX "Desktop\\.cpp$")
else()
    list(FILTER rmlkit_sources EXCLUDE REGEX "Web\\.cpp$")
endif()
if(NOT RMLKIT_VIDEO)
    list(FILTER rmlkit_sources EXCLUDE REGEX "/Video[A-Za-z]*\\.cpp$")
endif()

set(rmlkit_shaders RmlKit/UI/Backend/RenderShaders.slang)
if(RMLKIT_VIDEO)
    list(APPEND rmlkit_shaders RmlKit/UI/Backend/VideoShaders.slang)
endif()
noorrhi_add_shaders(RmlKitShaders ${rmlkit_shaders})

add_library(RmlKit STATIC ${rmlkit_sources})
add_library(RmlKit::RmlKit ALIAS RmlKit)
target_include_directories(RmlKit PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(RmlKit PUBLIC rmlui_backend plutovg::plutovg TBB::tbb RmlKitShaders nlohmann_json::nlohmann_json)
target_compile_options(RmlKit PUBLIC -fno-exceptions -fno-rtti)
target_compile_definitions(RmlKit
    PUBLIC PLATFORM_WINDOWS=$<BOOL:${PLATFORM_WINDOWS}> PLATFORM_LINUX=$<BOOL:${PLATFORM_LINUX}> PLATFORM_WEB=$<BOOL:${PLATFORM_WEB}>
        RMLKIT_VIDEO=$<BOOL:${RMLKIT_VIDEO}> PRODUCT_NAME="${CMAKE_PROJECT_NAME}"
    PRIVATE PRODUCT_VERSION="${CMAKE_PROJECT_VERSION}" KIT_UI_DIR="${rmlkit_ui_dir}")
target_precompile_headers(RmlKit PRIVATE <RmlUi/Core/Types.h> <RmlUi/Core/DataModelHandle.h> <algorithm> <expected> <format>
    <memory> <optional> <string> <string_view> <utility> <vector> "${CMAKE_CURRENT_SOURCE_DIR}/RmlKit/Core/StdGaps.h")
if(RMLKIT_VIDEO)
    target_link_libraries(RmlKit PUBLIC FFmpeg::FFmpeg)
endif()

if(PLATFORM_WINDOWS)
    #! The min and max macros of <windows.h> break std::min.
    target_compile_definitions(RmlKit PUBLIC NOMINMAX)
    target_link_libraries(RmlKit PUBLIC dwmapi ole32 shell32 crypt32)
elseif(PLATFORM_LINUX)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
    target_link_libraries(RmlKit PUBLIC PkgConfig::WAYLAND_CLIENT)
elseif(PLATFORM_WEB)
    target_link_options(RmlKit INTERFACE "--js-library=${RMLKIT_DIR}/web/library.js" "--pre-js=${RMLKIT_DIR}/web/files.js" -lwebsocket.js)
    set_property(TARGET RmlKit APPEND PROPERTY INTERFACE_LINK_DEPENDS "${RMLKIT_DIR}/web/library.js;${RMLKIT_DIR}/web/files.js")
    #! The JS side (web/files.js, web/library.js) calls these exports only by name, so the linker would otherwise drop their objects from the static library.
    foreach(export IN ITEMS rmlkit_mount_open rmlkit_mount_add rmlkit_mount_remove rmlkit_mount_slot rmlkit_paste rmlkit_url_view
                            rmlkit_dialog_chosen rmlkit_dialog_cancelled rmlkit_dialog_error rmlkit_file_dropped rmlkit_file_drop_complete)
        target_link_options(RmlKit INTERFACE "-Wl,--undefined=${export}")
    endforeach()
    #! BrowserMountWeb.cpp is a WasmFS backend, which only the own headers of Emscripten declare.
    target_include_directories(RmlKit SYSTEM PRIVATE "${EMSCRIPTEN_ROOT_PATH}/system/lib/wasmfs")
endif()

if(NOT PLATFORM_WEB)
    target_link_libraries(RmlKit PUBLIC ixwebsocket::ixwebsocket)
endif()
if(NOT PLATFORM_WEB)
    add_library(RmlKitServer STATIC RmlKit/Rpc/Server.cpp RmlKit/Rpc/Password.cpp RmlKit/Rpc/Http.cpp RmlKit/Rpc/BlobServer.cpp)
    add_library(RmlKit::Server ALIAS RmlKitServer)
    target_include_directories(RmlKitServer PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(RmlKitServer PRIVATE hv_static monocypher)
    if(WIN32)
        target_link_libraries(RmlKitServer PRIVATE bcrypt)
    endif()
    target_compile_options(RmlKitServer PUBLIC -fno-exceptions -fno-rtti)
endif()
