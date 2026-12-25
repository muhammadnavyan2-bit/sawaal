cmake_minimum_required(VERSION 3.20)
project(Sawaal LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(CURL REQUIRED)
find_package(Threads REQUIRED)

# Everything except the web server, so the tests can use it too.
add_library(engine STATIC
    src/AIEngine.cpp
    src/GeminiProtocol.cpp
    src/LLMClient.cpp
)
target_include_directories(engine PUBLIC src)
target_link_libraries(engine PUBLIC CURL::libcurl Threads::Threads)
target_compile_options(engine PRIVATE -Wall -Wextra)

add_executable(sawaal
    src/main.cpp
    src/ChatSession.cpp
    src/StaticFiles.cpp
)
# SYSTEM keeps warnings from the Crow library out of our build output.
target_include_directories(sawaal SYSTEM PRIVATE third_party)
target_link_libraries(sawaal PRIVATE engine)
target_compile_options(sawaal PRIVATE -Wall -Wextra)

if(WIN32)
    target_link_libraries(sawaal PRIVATE ws2_32 mswsock)
endif()

enable_testing()
add_executable(sawaal_tests tests/tests.cpp)
target_link_libraries(sawaal_tests PRIVATE engine)
add_test(NAME sawaal_tests COMMAND sawaal_tests)
