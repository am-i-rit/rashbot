cmake_minimum_required(VERSION 3.20)
project(rashbot)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(RASHBOT_GUI "Build the SDL3 graphical interface (rashbot-gui)" ON)

find_package(Threads REQUIRED)

# UCI engine: no SDL needed
add_executable(rashbot
    src/uci_main.cpp 
    src/uci.cpp 
    src/chessboard.cpp 
    src/search.cpp
)

target_link_libraries(rashbot PRIVATE Threads::Threads)

# SDL3 GUI: only built when enabled and SDL3 + SDL3_image are available
if(RASHBOT_GUI)
    find_package(SDL3 CONFIG QUIET)
    find_package(SDL3_image CONFIG QUIET)

    if(SDL3_FOUND AND SDL3_image_FOUND)
        add_executable(rashbot-gui 
            src/main.cpp 
            src/chessboard.cpp 
            src/perft.cpp 
            src/search.cpp
        )

        add_custom_command(TARGET rashbot-gui POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                ${CMAKE_SOURCE_DIR}/assets
                $<TARGET_FILE_DIR:rashbot-gui>/assets)

        target_link_libraries(rashbot-gui PRIVATE SDL3::SDL3 SDL3_image::SDL3_image)
    else()
        message(WARNING "SDL3 and/or SDL3_image not found: skipping rashbot-gui. "
                        "Install them to build the GUI, or pass -DRASHBOT_GUI=OFF to silence this warning.")
    endif()
endif()
