cmake_minimum_required(VERSION 3.22)
project(Qt6 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_PREFIX_PATH "C:/Qt/6.10.2/msvc2022_64")

find_package(Qt6 REQUIRED COMPONENTS Core Network HttpServer Sql)

add_executable(Qt6 main.cpp
        DB/database.cpp
        services/AuthService.cpp
        models.cpp
)
target_link_libraries(Qt6 PRIVATE Qt6::Core Qt6::Network Qt6::HttpServer Qt6::Sql)

add_executable(run_my_tests unitTest.cpp)

target_link_libraries(run_my_tests PRIVATE Qt6::Core Qt6::Network Qt6::HttpServer Qt6::Sql)

if (WIN32)
    get_target_property(_qt6_qmake_location Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qt6_bin_dir "${_qt6_qmake_location}" DIRECTORY)

    add_custom_command(TARGET Qt6 POST_BUILD
            COMMAND "${_qt6_bin_dir}/windeployqt.exe"
            --no-translations
            --no-system-d3d-compiler
            "$<TARGET_FILE:Qt6>"
            COMMENT "Running windeployqt for Qt6"
    )
endif ()