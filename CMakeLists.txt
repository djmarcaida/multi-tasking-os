cmake_minimum_required(VERSION 3.16)
project(csopesy_emulator CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_executable(csopesy
    src/main.cpp
    src/Utils.cpp
    src/Config.cpp
    src/BackingStore.cpp
    src/MemoryManager.cpp
    src/Instruction.cpp
    src/InstructionParser.cpp
    src/Process.cpp
    src/Scheduler.cpp
    src/Console.cpp
)
target_link_libraries(csopesy PRIVATE Threads::Threads)
if(MINGW)
    target_link_options(csopesy PRIVATE -static)
endif()
if(MSVC)
    target_compile_options(csopesy PRIVATE /W4)
else()
    target_compile_options(csopesy PRIVATE -Wall -Wextra)
endif()

add_custom_command(TARGET csopesy POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/config.txt $<TARGET_FILE_DIR:csopesy>)

add_executable(program_tests
    tests/ProgramTests.cpp
    src/Utils.cpp
    src/Instruction.cpp
    src/InstructionParser.cpp
    src/Process.cpp
    src/MemoryManager.cpp
    src/BackingStore.cpp
)
target_include_directories(program_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(program_tests PRIVATE Threads::Threads)
if(MINGW)
    target_link_options(program_tests PRIVATE -static)
endif()
if(MSVC)
    target_compile_options(program_tests PRIVATE /W4)
else()
    target_compile_options(program_tests PRIVATE -Wall -Wextra)
endif()

add_executable(memory_tests
    tests/MemoryTests.cpp
    src/MemoryManager.cpp
    src/BackingStore.cpp
)
target_include_directories(memory_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(memory_tests PRIVATE Threads::Threads)
if(MINGW)
    target_link_options(memory_tests PRIVATE -static)
endif()
if(MSVC)
    target_compile_options(memory_tests PRIVATE /W4)
else()
    target_compile_options(memory_tests PRIVATE -Wall -Wextra)
endif()
