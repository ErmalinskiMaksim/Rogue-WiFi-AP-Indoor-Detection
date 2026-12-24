cmake_minimum_required(VERSION 3.20)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(Station LANGUAGES CXX)

set(Boost_NO_BOOST_CMAKE ON)
set(CMAKE_AUTOMOC ON)

find_package(Boost REQUIRED)
find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Core Widgets)

qt_standard_project_setup()

# Resolve Qt MOC autogen errors
file(GLOB HEADERS_FOR_MOC
    ${CMAKE_CURRENT_SOURCE_DIR}/GUI/headers/GuiEngine.h
    ${CMAKE_CURRENT_SOURCE_DIR}/GUI/headers/GuiAnchorDialogWidget.h
    ${CMAKE_CURRENT_SOURCE_DIR}/GUI/headers/GuiMapWidget.h
    ${CMAKE_CURRENT_SOURCE_DIR}/GUI/headers/GuiStateMachine.h
)

# -------
file(GLOB SRC
    ${HEADERS_FOR_MOC}
    ${CMAKE_CURRENT_SOURCE_DIR}/GUI/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Logic/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Networking/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PositioningEngine/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/RogueApEngine/src/*.cpp
    # ${CMAKE_CURRENT_SOURCE_DIR}/Storage/src/*.cpp
)
add_executable(Station ${SRC})

# features
target_compile_features(Station PUBLIC cxx_std_23)

# options
target_compile_options(Station PRIVATE
    -Wstrict-aliasing
    -Wall
    -Wextra
    -Werror
    -Wpedantic
    -Wwrite-strings
    -Wmissing-declarations
    -Wmissing-include-dirs
    -Wfloat-equal
    -Wcast-align
    -Wimplicit-fallthrough
    -Wempty-body
    -Wuninitialized
    -Wmisleading-indentation
    -Wshadow
    -Wconversion
    -Wsign-compare
    -Wswitch-default
    -Wundef
)

target_compile_options(Station PRIVATE
    $<$<CONFIG:Debug>:
        -O0
        -g3
        -ggdb3
        -fno-elide-constructors
        -fno-strict-aliasing
        -fno-omit-frame-pointer
        -ftrapv
        -fstack-protector-strong
    >
)

target_compile_options(Station PRIVATE
    $<$<CONFIG:Release>:
        -O3
        -march=native
        -fno-plt
    >
)

# definitions
target_compile_definitions(Station PRIVATE
    $<$<CONFIG:Debug>:DEBUG>
)
target_compile_definitions(Station PRIVATE
    CERTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/certs"
)

target_include_directories(Station PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Common/headers
    ${CMAKE_CURRENT_SOURCE_DIR}/GUI/headers
    ${CMAKE_CURRENT_SOURCE_DIR}/Logic/headers
    ${CMAKE_CURRENT_SOURCE_DIR}/Networking/headers
    ${CMAKE_CURRENT_SOURCE_DIR}/PositioningEngine/headers
    ${CMAKE_CURRENT_SOURCE_DIR}/RogueApEngine/headers
    ${CMAKE_CURRENT_SOURCE_DIR}/Storage/headers
)

add_compile_options(-fdebug-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=.)

target_link_libraries(Station PRIVATE
    Boost::boost
    Threads::Threads
    OpenSSL::SSL
    OpenSSL::Crypto
    Qt::Widgets
    Qt::Core
)
