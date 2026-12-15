cmake_minimum_required(VERSION 3.28)
project(onall-obs VERSION 0.3.1 LANGUAGES CXX RC)

set(CMAKE_CXX_SCAN_FOR_MODULES OFF) # o projeto não usa módulos C++20
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

set(DEPS "${CMAKE_SOURCE_DIR}/.deps" CACHE PATH "Dependências baixadas")
list(APPEND CMAKE_PREFIX_PATH "${DEPS}/qt6")
find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Svg Widgets)

file(GLOB FONTES CONFIGURE_DEPENDS src/*.cpp src/*.hpp)
configure_file(src/versao.rc.in "${CMAKE_BINARY_DIR}/versao.rc" @ONLY)

add_library(onall-obs MODULE ${FONTES} "${CMAKE_BINARY_DIR}/versao.rc")
target_include_directories(onall-obs SYSTEM PRIVATE
  "${DEPS}/gen" "${DEPS}/obs-src/libobs" "${DEPS}/obs-src/frontend/api"
  "${DEPS}/obs-src/plugins/obs-websocket/lib" "${DEPS}/deps/include")
target_compile_definitions(onall-obs PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
  _CRT_SECURE_NO_WARNINGS ONALL_VERSAO="${PROJECT_VERSION}")
target_compile_options(onall-obs PRIVATE /W4 /utf-8 /MP /permissive- /external:W0)
target_link_libraries(onall-obs PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::Svg Qt6::Widgets
  "${DEPS}/implib/obs.lib" "${DEPS}/implib/obs-frontend-api.lib" crypt32 winhttp winmm)
