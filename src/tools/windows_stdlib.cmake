# Some MinGW libstdc++ installations declare string's move constructor as an
# external template without providing that symbol. Check the actual compiler
# and library together; instantiate locally only when that pair needs it.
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
    set(CMAKE_REQUIRED_DEFINITIONS -D_GLIBCXX_EXTERN_TEMPLATE=0)
    check_cxx_source_compiles("${_msga_string_move_probe}" MSGA_MINGW_LOCAL_STRING_MOVE_LINKS)
    if(NOT MSGA_MINGW_LOCAL_STRING_MOVE_LINKS)
        message(FATAL_ERROR "MinGW libstdc++ cannot link string moves, including local template instantiation")
    endif()
    add_compile_definitions($<$<COMPILE_LANGUAGE:CXX>:_GLIBCXX_EXTERN_TEMPLATE=0>)
endif()
unset(_msga_string_move_probe)
cmake_pop_check_state()
