#include <string>

// Explicitly instantiate the constructor declared by the installed headers
// but absent from this MinGW runtime. Enabled only by the failing link probe.
template std::basic_string<char>::basic_string(std::basic_string<char> &&) noexcept;
