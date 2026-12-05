cmake_minimum_required(VERSION 3.29)
include(../cmake/RmlKit.cmake)
project("RmlKit Playground" VERSION 1.0.0 LANGUAGES C CXX)

file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_executable(RmlKitPlayground ${sources})
rmlkit_add_app(RmlKitPlayground)
rmlkit_add_server(RmlKitPlaygroundServer Server/Main.cpp Server/CounterStore.cpp)

#! sqlite.org publishes the one-file SQLite only as a download, so CMake checks the file against the SHA3 hash from its download page.
if(TARGET RmlKitPlaygroundServer)
    include(FetchContent)
    FetchContent_Declare(sqlite URL https://sqlite.org/2026/sqlite-amalgamation-3540100.zip
        URL_HASH SHA3_256=92281c86e2957f9b9305890f9ac04204caa7b677cc868dc326d942689df28e30)
    FetchContent_MakeAvailable(sqlite)
    add_library(sqlite STATIC "${sqlite_SOURCE_DIR}/sqlite3.c")
    target_include_directories(sqlite SYSTEM PUBLIC "${sqlite_SOURCE_DIR}")
    target_compile_definitions(sqlite PRIVATE SQLITE_DQS=0 SQLITE_OMIT_LOAD_EXTENSION SQLITE_OMIT_DEPRECATED SQLITE_DEFAULT_MEMSTATUS=0)
    target_compile_options(sqlite PRIVATE -w)
    target_link_libraries(RmlKitPlaygroundServer PRIVATE sqlite)
endif()
