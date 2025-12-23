cmake_minimum_required(VERSION 3.10)
project(P2PChat)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Steamworks SDK path (relative to parent folder)
set(STEAMWORKS_SDK_PATH "${CMAKE_CURRENT_SOURCE_DIR}/..")

# Platform detection
if(WIN32)
    set(STEAM_LIB_PATH "${STEAMWORKS_SDK_PATH}/redistributable_bin/win64")
    # Detect compiler: MSVC uses .lib, MinGW uses direct .dll linking
    if(MSVC)
        set(STEAM_LIB "steam_api64.lib")
    else()
        # MinGW/GCC: Link DLL directly or use import library
        set(STEAM_LIB "${STEAM_LIB_PATH}/steam_api64.dll")
    endif()
    set(STEAM_DLL "${STEAM_LIB_PATH}/steam_api64.dll")
elseif(APPLE)
    set(STEAM_LIB_PATH "${STEAMWORKS_SDK_PATH}/redistributable_bin/osx")
    set(STEAM_LIB "${STEAM_LIB_PATH}/libsteam_api.dylib")
elseif(UNIX)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64")
        set(STEAM_LIB_PATH "${STEAMWORKS_SDK_PATH}/redistributable_bin/linux64")
    else()
        set(STEAM_LIB_PATH "${STEAMWORKS_SDK_PATH}/redistributable_bin/linux32")
    endif()
    set(STEAM_LIB "${STEAM_LIB_PATH}/libsteam_api.so")
endif()

# Include directories
include_directories(
    "${STEAMWORKS_SDK_PATH}/public/steam"
)

# Source files
add_executable(P2PChat
    main.cpp
)
add_executable(benchmark
    benchmark.cpp
)

# Link libraries
if(WIN32)
    if(MSVC)
        target_link_libraries(P2PChat 
            "${STEAM_LIB_PATH}/${STEAM_LIB}"
        )
        target_link_libraries(benchmark
            "${STEAM_LIB_PATH}/${STEAM_LIB}"
        )
#     else()
#       # MinGW/GCC: Link DLL directly
#         target_link_libraries(P2PChat 
#            "${STEAM_LIB}"
#        )
#        target_link_libraries(benchmark
#            "${STEAM_LIB}"
#        )
        # MinGW needs to link Windows libraries like ws2_32
#        target_link_libraries(P2PChat ws2_32)
#        target_link_libraries(benchmark ws2_32)
    endif()
    # Copy DLL to output directory
    add_custom_command(TARGET P2PChat POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${STEAM_DLL}"
        $<TARGET_FILE_DIR:P2PChat>
    )
else()
    target_link_libraries(P2PChat ${STEAM_LIB})
    target_link_libraries(benchmark ${STEAM_LIB})
    # Unix platforms need to link pthread
    if(UNIX)
        target_link_libraries(P2PChat pthread)
        target_link_libraries(benchmark pthread)
    endif()
endif()

# Copy steam_appid.txt to build directory
add_custom_command(TARGET P2PChat POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/steam_appid.txt"
    $<TARGET_FILE_DIR:P2PChat>
)
add_custom_command(TARGET benchmark POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/steam_appid.txt"
    $<TARGET_FILE_DIR:benchmark>
)
