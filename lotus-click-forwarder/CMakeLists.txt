cmake_minimum_required(VERSION 3.27)

project(lotus-click-forwarder
    DESCRIPTION "Forward Hyprland pointer clicks to fcitx5-lotus"
    VERSION 0.1
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE SRC "*.cpp")

add_library(lotus-click-forwarder SHARED ${SRC})

find_package(PkgConfig REQUIRED)
pkg_check_modules(deps REQUIRED IMPORTED_TARGET hyprland)
target_link_libraries(lotus-click-forwarder PRIVATE PkgConfig::deps)

set_target_properties(lotus-click-forwarder PROPERTIES
    OUTPUT_NAME "lotus-click-forwarder"
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

# Plugins resolve Hyprland's internal symbols from the running compositor at
# load time. The parent fcitx5 build adds -Wl,--no-undefined, so opt out for
# this target; the standalone hyprpm build does not need it but it is harmless.
if(NOT APPLE)
    target_link_options(lotus-click-forwarder PRIVATE "-Wl,--unresolved-symbols=ignore-all")
endif()

install(TARGETS lotus-click-forwarder)
