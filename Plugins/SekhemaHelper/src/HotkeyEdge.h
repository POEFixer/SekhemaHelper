#pragma once
// HotkeyEdge.h — when a key counts as pressed: once per press, and never for the press that
// bound it in the settings.

namespace sekhema {

class HotkeyEdge {
public:
    // Once per frame. `down`: the key `vk` is held now; `capturing`: the settings wait for a
    // key to bind. A key held from before it was bound, or while the settings waited, works
    // from its next press.
    bool Pressed(int vk, bool down, bool capturing) {
        const bool pressed = down && !m_down && !capturing && vk == m_vk;
        m_vk = vk;
        m_down = down || capturing;
        return pressed;
    }

private:
    int  m_vk = 0;
    bool m_down = false;
};

} // namespace sekhema
