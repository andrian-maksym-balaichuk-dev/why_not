include_guard(GLOBAL)

# Directory-wide on purpose: a fetched GoogleTest must be instrumented too.
if(WHYNOT_ENABLE_SANITIZERS)
    if(MSVC)
        add_compile_options(/fsanitize=address)
    else()
        add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

if(WHYNOT_ENABLE_CLANG_TIDY)
    find_program(WHYNOT_CLANG_TIDY clang-tidy HINTS /opt/homebrew/opt/llvm/bin REQUIRED)
endif()

if(WHYNOT_ENABLE_COVERAGE)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "WHYNOT_ENABLE_COVERAGE requires Clang/LLVM tools.")
    endif()
    add_compile_options(-fprofile-instr-generate -fcoverage-mapping)
    add_link_options(-fprofile-instr-generate)
endif()

# Call on every target this project owns. The flags never reach consumers.
function(whynot_configure_target target_name)
  set_target_properties(${target_name} PROPERTIES CXX_STANDARD ${WHYNOT_CXX_STANDARD} CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE
            /W4 /permissive- $<$<BOOL:${WHYNOT_WARNINGS_AS_ERRORS}>:/WX>)
    else()
        target_compile_options(${target_name} PRIVATE
            -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
            -Wswitch-enum -Wnon-virtual-dtor -Wold-style-cast -Wimplicit-fallthrough
            $<$<BOOL:${WHYNOT_WARNINGS_AS_ERRORS}>:-Werror>)
    endif()
    if(WHYNOT_ENABLE_CLANG_TIDY)
        set_target_properties(${target_name} PROPERTIES CXX_CLANG_TIDY "${WHYNOT_CLANG_TIDY}")
    endif()
endfunction()
