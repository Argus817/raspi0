cmake_minimum_required(VERSION 3.16)
project(raspi0_remote VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(JSONC REQUIRED IMPORTED_TARGET json-c)
find_package(Threads REQUIRED)

add_library(raspi0-hid src/hid.cpp)
target_include_directories(raspi0-hid PUBLIC include)
target_link_libraries(raspi0-hid PUBLIC Threads::Threads)
target_compile_options(raspi0-hid PRIVATE -Wall -Wextra -Wpedantic)

add_executable(raspi0-remote
    src/application.cpp
    src/config.cpp
    src/harp_controller.cpp
    src/http_server.cpp
    src/json_utils.cpp
    src/main.cpp
    src/spell_controller.cpp
)
target_include_directories(raspi0-remote PRIVATE include)
target_link_libraries(raspi0-remote PRIVATE raspi0-hid PkgConfig::JSONC Threads::Threads)
target_compile_options(raspi0-remote PRIVATE -Wall -Wextra -Wpedantic)

include(CTest)
if(BUILD_TESTING)
    add_executable(hid_test tests/hid_test.cpp)
    target_link_libraries(hid_test PRIVATE raspi0-hid)
    target_compile_options(hid_test PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME hid_reports COMMAND hid_test)
endif()

include(GNUInstallDirs)
install(TARGETS raspi0-remote RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY web/ DESTINATION ${CMAKE_INSTALL_DATADIR}/raspi0-remote/web)
install(FILES data/spells.json data/harp_sequence.json
        DESTINATION ${CMAKE_INSTALL_DATADIR}/raspi0-remote/defaults)
install(FILES packaging/raspi0-remote.service
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/systemd/system)
