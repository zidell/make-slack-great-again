// No plat video player on this system (macOS uses AVKit's own window).
#include "plat/video.h"

namespace plat::video {

std::unique_ptr<Player> Player::create(App &) {
    return nullptr;
}

} // namespace plat::video
