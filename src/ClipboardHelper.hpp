#pragma once

#include <cocos2d.h>
#include <string>

namespace gdmod {

class ClipboardHelper {
public:
    static std::string formatPosition(const cocos2d::CCPoint& pos);
    static bool copyToSystemClipboard(const std::string& text);
};

} // namespace gdmod
