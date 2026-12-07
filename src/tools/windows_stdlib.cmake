# Some MinGW libstdc++ installations declare string's move constructor as an
# external template without providing that symbol. Check the actual compiler
# and library together; supply the missing constructor only when needed.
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
    file(READ "${CMAKE_CURRENT_LIST_DIR}/windows_string_move.cpp" _msga_string_move_impl)
    check_cxx_source_compiles("${_msga_string_move_impl}\n${_msga_string_move_probe}"
        MSGA_MINGW_EXPLICIT_STRING_MOVE_LINKS)
    if(NOT MSGA_MINGW_EXPLICIT_STRING_MOVE_LINKS)
        message(FATAL_ERROR "MinGW libstdc++ cannot link string moves, including explicit instantiation")
    endif()
    add_library(msga_mingw_string_move OBJECT "${CMAKE_CURRENT_LIST_DIR}/windows_string_move.cpp")
    # An object, rather than an archive: it must be present even when the
    # reference comes from a static library later on the link line.
    link_libraries(msga_mingw_string_move)
    unset(_msga_string_move_impl)
endif()
unset(_msga_string_move_probe)
cmake_pop_check_state()
