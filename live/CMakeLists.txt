cmake_minimum_required(VERSION 3.28)
project(sunjoo_image_source_manager VERSION 2.0.0 LANGUAGES CXX)

get_filename_component(WORKSPACE "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(OBS_SDK "${WORKSPACE}/sdk/obs33-final/obs-studio-33.0.0" CACHE PATH "OBS 33 source SDK")
set(OBS_IMPORTS "${WORKSPACE}/sdk/lib33-final" CACHE PATH "OBS 33 import libraries")
set(QT_SDK "${WORKSPACE}/sdk/qt6" CACHE PATH "OBS Qt SDK")
find_package(Qt6 REQUIRED COMPONENTS Core Widgets PATHS "${QT_SDK}/lib/cmake" NO_DEFAULT_PATH)

file(STRINGS "${OBS_SDK}/libobs/obs-config.h" obs_major REGEX "^#define LIBOBS_API_MAJOR_VER 33$")
if(NOT obs_major)
    message(FATAL_ERROR "An OBS 33 SDK is required")
endif()
set(OBS_RELEASE_CANDIDATE 0)
set(OBS_BETA 0)
configure_file("${OBS_SDK}/libobs/obsconfig.h.in" "${CMAKE_BINARY_DIR}/generated/obsconfig.h")

add_library(sunjoo-image-source-manager MODULE manager.cpp conversion.cpp)
target_compile_features(sunjoo-image-source-manager PRIVATE cxx_std_17)
target_compile_definitions(sunjoo-image-source-manager PRIVATE
    NOMINMAX WIN32_LEAN_AND_MEAN MANAGER_VERSION="${PROJECT_VERSION}")
target_compile_options(sunjoo-image-source-manager PRIVATE /utf-8 /W4)
target_include_directories(sunjoo-image-source-manager PRIVATE
    "${OBS_SDK}/libobs" "${OBS_SDK}/frontend/api" "${CMAKE_BINARY_DIR}/generated")
target_link_libraries(sunjoo-image-source-manager PRIVATE
    "${OBS_IMPORTS}/obs.lib" "${OBS_IMPORTS}/obs-frontend-api.lib" Qt6::Core Qt6::Widgets)

option(IMAGE_MANAGER_TEST "Build the isolated OBS frontend integration probe" OFF)
if(IMAGE_MANAGER_TEST)
    add_library(sj-image-manager-probe MODULE tests/frontend.cpp)
    target_compile_features(sj-image-manager-probe PRIVATE cxx_std_17)
    target_compile_definitions(sj-image-manager-probe PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(sj-image-manager-probe PRIVATE /utf-8)
    target_include_directories(sj-image-manager-probe PRIVATE
        "${OBS_SDK}/libobs" "${OBS_SDK}/frontend/api" "${CMAKE_BINARY_DIR}/generated")
    target_link_libraries(sj-image-manager-probe PRIVATE
        "${OBS_IMPORTS}/obs.lib" "${OBS_IMPORTS}/obs-frontend-api.lib" Qt6::Core Qt6::Widgets)
endif()
