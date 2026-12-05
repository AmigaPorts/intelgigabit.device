# SPDX-License-Identifier: MPL-2.0
cmake_minimum_required(VERSION 3.14.0)
project(intelgigabit.device LANGUAGES C VERSION 1.0)

set(CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(CPM-init)

if(NOT TARGET pcie)
    CPMGetPackage(pcie.library)
endif()

if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "${CMAKE_SOURCE_DIR}/install" CACHE PATH "Install path" FORCE)
endif()

get_verstring(VERSTRING)

add_library(hardware_info OBJECT src/hardware.c src/devices.c)
target_include_directories(hardware_info PUBLIC include/private)
target_link_libraries(hardware_info PUBLIC pcie)
target_compile_options(hardware_info PRIVATE -Os -m68040 -fomit-frame-pointer -ffreestanding -fno-builtin -Wall -Wextra -Werror)

add_executable(IntelGigabitInfo src/info.c)
target_link_libraries(IntelGigabitInfo PRIVATE hardware_info)
target_compile_options(IntelGigabitInfo PRIVATE -Os -m68040 -Wall -Wextra -Werror)
target_link_options(IntelGigabitInfo PRIVATE -m68040)
install(TARGETS IntelGigabitInfo RUNTIME DESTINATION Utilities)

# Emulator test program, built but not shipped.
add_executable(SanaStress tests/sanastress.c)
target_compile_options(SanaStress PRIVATE -Os -m68040 -Wall -Wextra -Werror)
target_link_options(SanaStress PRIVATE -m68040)

add_executable(intelgigabit.device
    src/main.c
    src/beginio.c
    src/pcie.c
    src/transport.c
    src/reset.c
    src/unit.c
    src/sana.c
    src/stats.c
)

set_source_files_properties(src/beginio.c PROPERTIES
    COMPILE_OPTIONS "-fcall-saved-d1;-fcall-saved-a0;-fcall-saved-a1")

target_include_directories(intelgigabit.device PRIVATE include/private)
target_compile_definitions(intelgigabit.device PRIVATE
    VERSION_STRING="${VERSTRING}"
    LIBRARY_VERSION=${PROJECT_VERSION_MAJOR}
    LIBRARY_REVISION=${PROJECT_VERSION_MINOR}
    LIBRARY_NAME="${PROJECT_NAME}"
)
target_compile_options(intelgigabit.device PRIVATE -Os -m68040 -fomit-frame-pointer
    -ffreestanding -fno-builtin -fno-common -Wall -Wextra -Werror)
set_property(TARGET intelgigabit.device APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ldscript.lds")
target_link_options(intelgigabit.device PRIVATE -m68020 -nostdlib -nostartfiles -s
    "-Wl,-T${CMAKE_CURRENT_SOURCE_DIR}/ldscript.lds"
    "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/intelgigabit.device.map")
target_link_libraries(intelgigabit.device PRIVATE hardware_info pcie gcc)

check_rom(intelgigabit.device intelgigabit.device)
bin_to_header(intelgigabit.device)

add_project_info(
    "intelgigabit.device for AmigaOS 3.x"
    "1274906+sidick@users.noreply.github.com (Simon Dick)"
    "driver/net"
    "m68k-amigaos"
)
add_aminet_readme_generator(intelgigabit.device "intelgigabit.device.readme")

install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/intelgigabit.device DESTINATION Devs/Networks)
install(FILES NetInterfaces/IntelGigabit DESTINATION Storage/NetInterfaces)
install(FILES README.md SOURCES.md LICENSE COPYING.BSD DESTINATION Documentation/intelgigabit.device)
