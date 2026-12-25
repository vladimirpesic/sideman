#include "ui/Popovers.h"

#include <algorithm>
#include <vector>

namespace sideman::ui
{
namespace
{
// A popover this helper owns: its content and its box (JUCE's launchAsynchronously would own both itself).
struct Popup
{
    std::unique_ptr<juce::Component> content;
    std::unique_ptr<juce::CallOutBox> box;
    const juce::Component* window = nullptr; // the plugin window it was opened from; compared, never used
};

struct Registry
{
    std::vector<const juce::Component*> owners;
    std::vector<std::unique_ptr<Popup>> open;

    [[nodiscard]] const juce::Component* ownerOf(const juce::Component& component) const
    {
        for (const auto* node = &component; node != nullptr; node = node->getParentComponent())
        {
            if (std::ranges::find(owners, node) != owners.end())
                return node;
        }
        return nullptr;
    }

    // A popover was dismissed (Esc, a click outside, its own action): it is deleted on the next turn of the message
    // loop, out of the modal manager's call.
    void dismissed(const juce::CallOutBox* box)
    {
        juce::MessageManager::callAsync(
            [this, box]
            { std::erase_if(open, [box](const std::unique_ptr<Popup>& popup) { return popup->box.get() == box; }); });
    }
};

Registry& registry()
{
    static Registry instance; // the plugin's windows, all on the message thread
    return instance;
}
} // namespace

void Popovers::addOwner(juce::Component& window)
{
    auto& all = registry();
    if (std::ranges::find(all.owners, &window) == all.owners.end())
        all.owners.push_back(&window);
}

void Popovers::closeAll(juce::Component& window)
{
    auto& all = registry();
    std::erase(all.owners, &window);
    // Deleted now, not on a later turn of the message loop: their content refers to the instance going away. The
    // modal manager lets go of a box that is deleted.
    std::erase_if(all.open, [&window](const std::unique_ptr<Popup>& popup) { return popup->window == &window; });
}

juce::CallOutBox& Popovers::open(std::unique_ptr<juce::Component> content, juce::Component& anchor)
{
    return open(std::move(content), anchor.getScreenBounds(), anchor);
}

juce::CallOutBox& Popovers::open(std::unique_ptr<juce::Component> content, juce::Rectangle<int> screenArea,
                                 juce::Component& opener)
{
    auto& all = registry();
    auto popup = std::make_unique<Popup>();
    popup->content = std::move(content);
    popup->box = std::make_unique<juce::CallOutBox>(*popup->content, screenArea, nullptr);
    popup->window = all.ownerOf(opener);
    auto& box = *popup->box;
    all.open.push_back(std::move(popup));
    box.setVisible(true);
    box.enterModalState(true, juce::ModalCallbackFunction::create([&all, raw = &box](int) { all.dismissed(raw); }),
                        false);
    return box;
}

int Popovers::openFrom(const juce::Component& window)
{
    const auto& all = registry();
    return static_cast<int>(std::ranges::count_if(all.open, [&window](const std::unique_ptr<Popup>& popup)
                                                  { return popup->window == &window; }));
}
} // namespace sideman::ui
