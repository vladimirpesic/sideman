#include "ui/AdaptiveQuality.h"

namespace sideman::ui
{
void AdaptiveQuality::addFrame(double renderMs)
{
    if (reduced)
        return;
    slowRun = renderMs > frameBudgetMs ? slowRun + 1 : 0;
    if (slowRun < slowFramesInARow)
        return;
    reduced = true;
    if (degradeHandler)
        degradeHandler();
}

void AdaptiveQuality::reset() noexcept
{
    slowRun = 0;
    reduced = false;
}
} // namespace sideman::ui
