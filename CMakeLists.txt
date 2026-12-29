cmake_minimum_required(VERSION 3.16.0)
project(bangcardgame VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(WIN32)
    if (MSVC)
        add_compile_options(/bigobj)
        add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
        add_compile_definitions(_SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING)
    elseif(MINGW)
        add_compile_options(-fno-ms-extensions)
        add_compile_options(-Wa,-mbig-obj)
        link_libraries(stdc++exp)
    endif()
    add_compile_definitions(_WIN32_WINNT=0x0601)
else()
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        add_compile_options(-fno-gnu-unique)
    endif()
endif()

# common dependencies

add_library(banglibs INTERFACE)

# reflect

add_subdirectory(external/reflect)
target_link_libraries(banglibs INTERFACE reflect)

# rapidjson

add_subdirectory(external/rapidjson)
target_link_libraries(banglibs INTERFACE RapidJSON)

# sqlite

find_package(SQLite3 REQUIRED)
target_link_libraries(banglibs INTERFACE SQLite::SQLite3)

# server-only dependencies

add_library(serverlibs INTERFACE)

# uwebsockets

add_subdirectory(external/uwebsockets)
target_link_libraries(serverlibs INTERFACE uwebsockets)

# cxxopts

find_package(cxxopts REQUIRED)
target_link_libraries(serverlibs INTERFACE cxxopts::cxxopts)

# libpng

find_package(PNG REQUIRED)
target_link_libraries(serverlibs INTERFACE PNG::PNG)

# banggame library

add_library(banggame MODULE "")
set_target_properties(banggame PROPERTIES POSITION_INDEPENDENT_CODE ON OUTPUT_NAME "banggame")

target_include_directories(banggame PRIVATE src)
target_link_libraries(banggame PRIVATE banglibs)

# bang server executable

add_executable(bangserver "")

target_include_directories(bangserver PRIVATE src)
target_link_libraries(bangserver PRIVATE serverlibs banglibs ${CMAKE_DL_LIBS})

if(WIN32)
    # the module imports the logging functions from the executable
    target_compile_definitions(bangserver PRIVATE BANG_BUILDING_HOST)
    set_target_properties(bangserver PROPERTIES ENABLE_EXPORTS ON)
    set_target_properties(banggame PROPERTIES PREFIX "lib")
    target_link_libraries(banggame PRIVATE bangserver)
else()
    target_link_options(bangserver PRIVATE
        "LINKER:--export-dynamic-symbol=check_logging_level"
        "LINKER:--export-dynamic-symbol=do_log"
    )
endif()

add_subdirectory(src)