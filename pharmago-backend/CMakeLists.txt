cmake_minimum_required(VERSION 3.16)
project(PharmaGoBackend LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# 1. Fetch standalone Asio first so Crow finds its headers
FetchContent_Declare(
    asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG asio-1-30-2
)
FetchContent_MakeAvailable(asio)
set(ASIO_INCLUDE_DIR "${asio_SOURCE_DIR}/asio/include" CACHE PATH "" FORCE)

# 2. Fetch Crow and nlohmann/json
FetchContent_Declare(
    Crow
    GIT_REPOSITORY https://github.com/CrowCpp/Crow.git
    GIT_TAG v1.2.0
)
FetchContent_Declare(
    json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
)
FetchContent_MakeAvailable(Crow json)

add_executable(pharmago_server src/main.cpp)
target_include_directories(pharmago_server PRIVATE include "${ASIO_INCLUDE_DIR}")
target_link_libraries(pharmago_server PRIVATE Crow::Crow nlohmann_json::nlohmann_json)

if(WIN32)
    target_compile_definitions(pharmago_server PRIVATE _WIN32_WINNT=0x0A00)
    target_link_libraries(pharmago_server PRIVATE ws2_32 mswsock)
endif()