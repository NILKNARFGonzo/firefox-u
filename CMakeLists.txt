cmake_minimum_required(VERSION 3.20)
project(firefox_u LANGUAGES CXX)

find_package(CURL REQUIRED)

add_library(browser_core source/firefoxu/browser_core.cpp)
target_include_directories(browser_core PUBLIC source)
target_compile_features(browser_core PUBLIC cxx_std_17)

add_library(browser_transport source/transport.cpp)
target_include_directories(browser_transport PUBLIC source)
target_link_libraries(browser_transport PUBLIC browser_core CURL::libcurl)
target_compile_features(browser_transport PUBLIC cxx_std_17)

add_executable(firefox-u-host tools/host_main.cpp)
target_link_libraries(firefox-u-host PRIVATE browser_transport)

include(CTest)
if(BUILD_TESTING)
    add_executable(browser-core-tests tests/browser_core_tests.cpp)
    target_link_libraries(browser-core-tests PRIVATE browser_transport)
    add_test(NAME browser-core-tests COMMAND browser-core-tests)
endif()
