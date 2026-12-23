#pragma once

#include <functional>

namespace sideman::ui
{
// The adaptive quality monitor (plan §5.2, UX_SPEC §12, task P6.5): the editor reports how long each frame took to
// draw; after 30 frames in a row over 12 ms the effects are reduced (glass becomes opaque surface 1, no noise, the
// level-1 shadow only) until the window opens again. Message thread.
class AdaptiveQuality
{
public:
    static constexpr double frameBudgetMs = 12.0;
    static constexpr int slowFramesInARow = 30;

    // A frame took `renderMs` to draw.
    void addFrame(double renderMs);

    [[nodiscard]] bool degraded() const noexcept { return reduced; }

    [[nodiscard]] int slowFrames() const noexcept { return slowRun; }

    // The window opened again: full effects.
    void reset() noexcept;

    // Called once when the effects are reduced.
    void onDegrade(std::function<void()> handler) { degradeHandler = std::move(handler); }

private:
    int slowRun = 0;
    bool reduced = false;
    std::function<void()> degradeHandler;
};
} // namespace sideman::ui
