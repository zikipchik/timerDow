cmake_minimum_required(VERSION 3.20)
project(untitled CXX)

set(CMAKE_CXX_STANDARD 20)

set(OpenCV_DIR "C:/OpenCV-MinGW-Build-OpenCV-4.5.5-x64/x64/mingw/lib")

find_package(OpenCV REQUIRED)
include_directories(${OpenCV_INCLUDE_DIRS})

add_executable(${PROJECT_NAME} WIN32 main.cpp resources.rc)

target_link_libraries(${PROJECT_NAME}
        PRIVATE
        ${OpenCV_LIBS}
        d3d11
        dxgi
)

if(WIN32 AND MINGW)
    target_link_options(${PROJECT_NAME} PRIVATE
            -municode
            -static-libgcc
            -static-libstdc++
    )
endif()

if(WIN32 AND OpenCV_FOUND)
    set(OPENCV_BIN_DIR "C:/OpenCV-MinGW-Build-OpenCV-4.5.5-x64/x64/mingw/bin")
    get_filename_component(MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)

    file(GLOB OPENCV_DLLS "${OPENCV_BIN_DIR}/*.dll")
    file(GLOB MINGW_DLLS
            "${MINGW_BIN_DIR}/libstdc++*.dll"
            "${MINGW_BIN_DIR}/libgcc*.dll"
            "${MINGW_BIN_DIR}/libwinpthread*.dll"
    )

    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${OPENCV_DLLS}
            ${MINGW_DLLS}
            $<TARGET_FILE_DIR:${PROJECT_NAME}>
            COMMENT "Copying OpenCV and MinGW DLLs to output directory..."
    )
endif()
