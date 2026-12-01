cmake_minimum_required(VERSION 3.16)
project(sish LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

option(ENABLE_SANITIZERS
    "Enable AddressSanitizer and UndefinedBehaviorSanitizer" ON)

add_executable(sish
    src/main.c
    src/system/path.c
    src/utils/file_utils.c
    src/utils/logger.c
    src/lexer/lexer.c
    src/parser/parser.c
    src/exec/executor.c
    src/commands/command.c
    src/commands/cd.c
    src/commands/exit.c
    src/commands/jobs.c
    src/commands/limit.c
)

find_library(READLINE_LIB readline REQUIRED)

target_link_libraries(sish PRIVATE ${READLINE_LIB})

target_include_directories(sish PRIVATE src)

target_compile_definitions(sish PRIVATE _POSIX_C_SOURCE=200809L)

target_compile_options(sish PRIVATE
    -Wall
    -Wextra
    -Werror
    -Wpedantic
)

if(ENABLE_SANITIZERS)
    target_compile_options(sish PRIVATE -g -fsanitize=address,undefined)
    target_link_options(sish PRIVATE -fsanitize=address,undefined)
endif()
