cmake_minimum_required(VERSION 3.29)
include(../cmake/RmlKit.cmake)
project("RmlKit Playground" VERSION 1.0.0 LANGUAGES C CXX)

file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_executable(RmlKitPlayground ${sources})
rmlkit_add_app(RmlKitPlayground)
