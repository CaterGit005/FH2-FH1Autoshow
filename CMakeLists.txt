cmake_minimum_required(VERSION 3.20)
project(gridcarmenu VERSION 1.0.2 LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# The platform: gives us fh2mod_api (fh2mod.h). Its own DLLs are built too but are not shipped by this repo's install step.
add_subdirectory(fh2-mod-platform)

add_library(gridcarmenu SHARED src/gridcarmenu.cpp src/gamecore.cpp src/layout.cpp src/favorites.cpp src/texts.cpp src/gridcarmenu.rc)
target_link_libraries(gridcarmenu PRIVATE fh2mod_api)
target_compile_definitions(gridcarmenu PRIVATE
    GRIDCARMENU_VERSION="${PROJECT_VERSION}" UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
    GRIDCARMENU_VER_MAJOR=${PROJECT_VERSION_MAJOR} GRIDCARMENU_VER_MINOR=${PROJECT_VERSION_MINOR}
    GRIDCARMENU_VER_PATCH=${PROJECT_VERSION_PATCH})
set_target_properties(gridcarmenu PROPERTIES OUTPUT_NAME GridCarMenu PREFIX "")
set_source_files_properties(src/gridcarmenu.rc PROPERTIES OBJECT_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/xaml/A_CarSelect.xaml)
if(NOT MSVC)
    target_compile_options(gridcarmenu PRIVATE -Wall -Wextra -fms-extensions)
    target_link_options(gridcarmenu PRIVATE -static)
endif()
