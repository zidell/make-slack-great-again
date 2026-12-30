#pragma once

#include "base/file.h"
#include "base/str.h"
#include "screens/common/file_dialogs.h"

#include <algorithm>

namespace screens {

// Compare digit runs by magnitude without converting long numbers to integers.
inline bool attachmentNameLess(std::string_view a, std::string_view b) {
    constexpr std::string_view digits = "0123456789";
    while (!a.empty() && !b.empty()) {
        if (digits.find(a.front()) != a.npos && digits.find(b.front()) != b.npos) {
            auto number = [](std::string_view &s) {
                const auto run = s.substr(0, s.find_first_not_of("0123456789"));
                s.remove_prefix(run.size());
                return run.substr(std::min(run.size(), run.find_first_not_of('0')));
            };
            const auto x = number(a), y = number(b);
            if (x.size() != y.size())
                return x.size() < y.size();
            if (x != y)
                return x < y;
            continue;
        }
        const unsigned char x = str::asciiLower(a.front()), y = str::asciiLower(b.front());
        if (x != y)
            return x < y;
        a.remove_prefix(1);
        b.remove_prefix(1);
    }
    return a.empty() && !b.empty();
}

inline std::vector<std::string> droppedAttachments(const plat::Event *raw) {
    auto paths = droppedFiles(raw);
    if (paths.size() > 1)
        std::stable_sort(paths.begin(), paths.end(), [](const auto &a, const auto &b) {
            return attachmentNameLess(file::baseName(a), file::baseName(b));
        });
    return paths;
}

} // namespace screens
