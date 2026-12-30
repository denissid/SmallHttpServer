cmake_minimum_required(VERSION 3.5)

project(small_http)

set (CMAKE_BINARY_DIR ${CMAKE_SOURCE_DIR}/bin)
set (EXECUTABLE_OUTPUT_PATH ${CMAKE_BINRY_DIR})
set (LIBRARY_OUTPUT_PATH ${CMAKE_BINARY_DIR})

set (SOURCES_FILES_MAIN main.cpp)

set (SOURCES_FILES_TEST mainTests.cpp)

set (SOURCES_FILES  Options.cpp Server.cpp  ClientSocket.cpp
    HTTPPacket.cpp  Worker.cpp  ThreadSafeStack.cpp nlohmann/json.hpp Logger.cpp 
    ServerSocket.cpp TLSContext.cpp TLSSocket.cpp SocketHelper.cpp)

#set (CMAKE_CXX_FLAGS "-std=c++26 -fsanitize=address,undefined -O0 -g -pthread -Wl,--wrap=__cxa_throw")
#set (CMAKE_CXX_FLAGS "-std=c++26 -fsanitize=undefined,thread -O0 -g -pthread -Wl,--wrap=__cxa_throw")
set (CMAKE_CXX_FLAGS "-std=c++26 -DNDEBUG -O3  -pthread -Wl,--wrap=__cxa_throw")

find_package(OpenSSL REQUIRED)

include_directories("${PROJECT_SOURCE_DIR}")

add_executable (final ${PROJECT_SOURCE_DIR}/${SOURCES_FILES} ${PROJECT_SOURCE_DIR}/${SOURCES_FILES_MAIN})
target_compile_options(final PRIVATE -fno-omit-frame-pointer)
target_link_libraries(final OpenSSL::SSL OpenSSL::Crypto stdc++exp)

add_executable (tests ${PROJECT_SOURCE_DIR}/${SOURCES_FILES} ${PROJECT_SOURCE_DIR}/${SOURCES_FILES_TEST} )
target_link_libraries(tests OpenSSL::SSL  OpenSSL::Crypto stdc++exp)
