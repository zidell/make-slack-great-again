#pragma once

#include "base/str.h"
#include <string>

namespace shell {

// Complete only the outgoing copy. The editor and saved draft stay verbatim.
inline std::string closeOutgoingFence(std::string text) {
    constexpr auto none = std::string::npos;
    size_t open = none;
    for (size_t at = 0; (at = text.find("```", at)) != none; at += 3)
        open = open == none ? at : none;
    if (open == none || str::trim(std::string_view(text).substr(open + 3)).empty())
        return text;

    // The block parser expects a fence at the beginning of a line.
    const size_t start = text.rfind('\n', open) + 1;
    if (!str::trim(std::string_view(text).substr(start, open - start)).empty())
        text.insert(open++, 1, '\n');
    // A word followed only by a newline is code, not a language hint.
    const auto newline = text.find('\n', open);
    if (newline != none && str::trim(std::string_view(text).substr(newline)).empty())
        text.insert(open + 3, 1, '\n');
    if (newline != none && text.back() != '\n')
        text += '\n';
    text += "```";
    return text;
}

} // namespace shell
