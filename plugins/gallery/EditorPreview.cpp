// sideman-editor-preview: the plugin window, built from the plugin's own processor and editor in an app, for the
// owner's review and the T7 renders. A development tool, never shipped. It uses the engine that is running (the
// discovery file in the per-user folders), as the plugin does when another instance started it.
//
//   sideman-editor-preview                 opens the window
//   sideman-editor-preview --render PNG    opens it, waits for the engine and the suggestions, writes it at 200 %
//   … --settings                           opens Settings first

#include "SidemanProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace
{
constexpr int settleMs = 8000;

// The button labelled `label` anywhere in `root`.
juce::Button* findButton(juce::Component& root, const juce::String& label)
{
    std::vector<juce::Component*> pending{&root};
    while (!pending.empty())
    {
        auto* component = pending.back();
        pending.pop_back();
        if (auto* button = dynamic_cast<juce::Button*>(component);
            button != nullptr && (button->getTitle() == label || button->getButtonText() == label))
            return button;
        for (auto* child : component->getChildren())
            pending.push_back(child);
    }
    return nullptr;
}

class PreviewApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Sideman editor preview"; }

    const juce::String getApplicationVersion() override { return "1"; }

    void initialise(const juce::String& commandLine) override
    {
        const auto arguments = juce::StringArray::fromTokens(commandLine, true);
        processor = std::make_unique<sideman::SidemanProcessor>();
        processor->prepareToPlay(48'000.0, 512);
        window = std::make_unique<juce::DocumentWindow>(getApplicationName(), juce::Colours::black,
                                                        juce::DocumentWindow::allButtons);
        window->setUsingNativeTitleBar(true);
        window->setContentOwned(processor->createEditor(), true);
        window->setResizable(true, false);
        window->centreWithSize(window->getWidth(), window->getHeight());
        window->setVisible(true);
        if (arguments.contains("--settings"))
        {
            if (auto* settings = findButton(*window->getContentComponent(), "Settings"))
                settings->triggerClick();
        }
        const auto at = arguments.indexOf("--render");
        if (at < 0)
            return;
        const auto image = juce::File::getCurrentWorkingDirectory().getChildFile(arguments[at + 1].unquoted());
        juce::Timer::callAfterDelay(
            settleMs,
            [this, image]
            {
                auto* editor = window->getContentComponent();
                const auto snapshot = editor->createComponentSnapshot(editor->getLocalBounds(), true, 2.0f);
                image.deleteFile();
                juce::FileOutputStream out(image);
                juce::PNGImageFormat png;
                setApplicationReturnValue(out.openedOk() && png.writeImageToStream(snapshot, out) ? 0 : 1);
                quit();
            });
    }

    void shutdown() override
    {
        window = nullptr;
        processor = nullptr;
    }

    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<sideman::SidemanProcessor> processor;
    std::unique_ptr<juce::DocumentWindow> window;
};
} // namespace

// JUCE's application entry point casts argv to const char** (Clang's -Wcast-qual); the cast is JUCE's own.
JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE("-Wcast-qual")
START_JUCE_APPLICATION(PreviewApplication)
JUCE_END_IGNORE_WARNINGS_GCC_LIKE
