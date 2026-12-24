#include "studworks/platform.hpp"

namespace studworks {

// SDL2 is the single keyboard and mouse path. DirectInput 8 is not duplicated here
// because the current Windows client has no compatibility requirement that SDL2
// cannot already satisfy.

void clear_edge_keys(InputState& input) {
    input.left_pressed = false;
    input.key_escape = false;
    input.key_slash = false;
    input.key_l = false;
    input.key_r = false;
    input.key_enter = false;
    input.key_backspace = false;
}

}  // namespace studworks
