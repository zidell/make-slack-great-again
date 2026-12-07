# Some MinGW GCC size builds call string's local C4 constructor clone from
# another translation unit. Disable constructor decloning only when a real
# link probe reproduces that failure and the flag fixes it.
if(NOT MINGW OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    return()
endif()

include(CheckCXXSourceCompiles)
include(CMakePushCheckState)
cmake_push_check_state(RESET)
set(CMAKE_REQUIRED_FLAGS "${MSGA_SIZE_OPT} -fno-exceptions -fno-rtti")
set(_msga_string_move_probe [[
#include <string>
#include <optional>
#include <functional>
__attribute__((noinline)) std::string moveString(std::string s) { return s; }
int main(int argc, char **argv) {
    std::optional<std::string> s(argv[0]);
    std::function<std::string(std::string)> f = moveString;
    return f(std::move(*s)).empty();
}
]])
check_cxx_source_compiles("${_msga_string_move_probe}" MSGA_MINGW_STRING_MOVE_LINKS)
if(NOT MSGA_MINGW_STRING_MOVE_LINKS)
    string(APPEND CMAKE_REQUIRED_FLAGS " -fno-declone-ctor-dtor")
    check_cxx_source_compiles("${_msga_string_move_probe}" MSGA_MINGW_STRING_MOVE_WITHOUT_DECLONING)
    if(NOT MSGA_MINGW_STRING_MOVE_WITHOUT_DECLONING)
        message(FATAL_ERROR "MinGW cannot link string moves even with constructor decloning disabled")
    endif()
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-declone-ctor-dtor>)
endif()
unset(_msga_string_move_probe)
cmake_pop_check_state()
