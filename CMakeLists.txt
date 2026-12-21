cmake_minimum_required(VERSION 3.16)
project(RemoteSensingPlatform LANGUAGES CXX)

add_library(engine STATIC
    backend/engine/mask_analysis.cpp

    backend/services/experiments.cpp
    backend/api/routes.cpp
    backend/database/catalog.cpp
)
target_compile_features(engine PRIVATE cxx_std_17)
target_compile_definitions(engine PRIVATE
    REMOTE_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
    REMOTE_EUROSAT_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/models/eurosat-resnet50-opencv.onnx"
    REMOTE_FLAIR_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/models/flair_12cl_resnet34_unet.onnx"
    REMOTE_BUILDING_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/models/panoptes-buildings-v1.onnx"
    REMOTE_WEB_DIR="${CMAKE_CURRENT_SOURCE_DIR}/web"
)
set_target_properties(engine PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(engine SYSTEM PRIVATE third_party/cpp-httplib)
if(MSVC)
    target_compile_options(engine PRIVATE /EHsc /utf-8 /bigobj)
endif()
if(WIN32)
    target_link_libraries(engine PRIVATE ws2_32 winsqlite3)
endif()

if(WIN32)
    find_package(OpenCV REQUIRED COMPONENTS core imgcodecs imgproc dnn HINTS "C:/opencv/build")
else()
    find_package(OpenCV REQUIRED COMPONENTS core imgcodecs imgproc dnn)
endif()
target_link_libraries(engine PRIVATE opencv_core opencv_imgcodecs opencv_imgproc opencv_dnn)

include(CTest)
if(BUILD_TESTING)
    add_executable(survey_test tests/cpp/survey_test.cpp)
    add_executable(experiments_test tests/cpp/experiments_test.cpp)
    target_compile_features(experiments_test PRIVATE cxx_std_17)
    target_link_libraries(experiments_test PRIVATE opencv_core opencv_imgproc)
    if(MSVC)
        target_compile_options(experiments_test PRIVATE /utf-8)
    endif()
    add_test(NAME parallel_and_graph COMMAND experiments_test)
    target_compile_features(survey_test PRIVATE cxx_std_17)
    target_link_libraries(survey_test PRIVATE opencv_core opencv_imgproc)
    if(MSVC)
        target_compile_options(survey_test PRIVATE /utf-8)
    endif()
    add_test(NAME survey_algorithms COMMAND survey_test)
endif()
function(verified_header name url sha)
    set(dst "${CMAKE_BINARY_DIR}/${name}")
    if(EXISTS "${dst}")
        file(SHA256 "${dst}" actual)
        if(actual STREQUAL sha)
            return()
        endif()
    endif()
    file(DOWNLOAD "${url}" "${dst}.part" EXPECTED_HASH "SHA256=${sha}"
         TIMEOUT 180 INACTIVITY_TIMEOUT 45 TLS_VERIFY ON)
    file(RENAME "${dst}.part" "${dst}")
endfunction()
verified_header(json.hpp https://raw.githubusercontent.com/nlohmann/json/v3.11.3/single_include/nlohmann/json.hpp 9bea4c8066ef4a1c206b2be5a36302f8926f7fdc6087af5d20b417d0cf103ea6)
verified_header(onnxruntime_c_api.h https://raw.githubusercontent.com/microsoft/onnxruntime/v1.19.2/include/onnxruntime/core/session/onnxruntime_c_api.h f4047359e0dbf2078fff0e88bfb806de3c2b8891a895ac0dffdc3dfcb8bb489b)
target_include_directories(engine SYSTEM PRIVATE "${CMAKE_BINARY_DIR}")
target_link_libraries(engine PRIVATE winhttp)
target_sources(engine PRIVATE backend/engine/image_engine.cpp backend/engine/analysis_strategy.cpp backend/gis/geodata.cpp backend/services/analysis_service.cpp backend/api/desktop.cpp)

target_sources(engine PRIVATE backend/services/reports.cpp backend/services/tools.cpp)
if(BUILD_TESTING)
    add_executable(evaluation_test tests/cpp/evaluation_test.cpp)
    target_include_directories(evaluation_test PRIVATE "${CMAKE_BINARY_DIR}")
    target_compile_definitions(evaluation_test PRIVATE REMOTE_WEB_DIR="${CMAKE_SOURCE_DIR}/web"  MODEL_DIR=".")
    target_compile_features(evaluation_test PRIVATE cxx_std_17)
    target_link_libraries(evaluation_test PRIVATE opencv_core opencv_imgproc)
    if(MSVC)
        target_compile_options(evaluation_test PRIVATE /utf-8)
    endif()
    add_test(NAME spatial_and_metrics COMMAND evaluation_test)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent)
add_executable(RemoteSensing WIN32 native/app.cpp native/bridge.cpp)
target_compile_features(RemoteSensing PRIVATE cxx_std_17)
target_compile_options(RemoteSensing PRIVATE /utf-8 /bigobj /EHsc /MP)
target_include_directories(RemoteSensing PRIVATE third_party/cpp-httplib "${CMAKE_BINARY_DIR}")
target_compile_definitions(RemoteSensing PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN QT_NO_KEYWORDS REMOTE_WEB_DIR="${CMAKE_SOURCE_DIR}/web")
target_link_libraries(RemoteSensing PRIVATE engine Qt6::Widgets Qt6::Concurrent gdiplus ws2_32 bcrypt)
foreach(lib Qt6::Widgets Qt6::Core Qt6::Gui Qt6::Concurrent opencv_world)
 add_custom_command(TARGET RemoteSensing POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:${lib}>" "$<TARGET_FILE_DIR:RemoteSensing>")
endforeach()
add_custom_command(TARGET RemoteSensing POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:RemoteSensing>/platforms"
 COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::QWindowsIntegrationPlugin>" "$<TARGET_FILE_DIR:RemoteSensing>/platforms")


target_link_libraries(RemoteSensing PRIVATE opencv_core opencv_imgproc opencv_imgcodecs)
add_custom_command(TARGET RemoteSensing POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:RemoteSensing>/imageformats"
 COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::QJpegPlugin>" "$<TARGET_FILE_DIR:RemoteSensing>/imageformats"
 COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>" "$<TARGET_FILE_DIR:RemoteSensing>/platforms")
