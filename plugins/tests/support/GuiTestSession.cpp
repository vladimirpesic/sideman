// The GUI session of the UI test runs (task P6.5): JUCE's GUI is initialised once before the first test and shut down
// after the last, as in the plugin, so components repaint on a real message thread and JUCE's shared GUI objects
// (desktop, typeface cache, default look) are released before the program ends.

#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace
{
class GuiTestSession final : public Catch::EventListenerBase
{
public:
    using Catch::EventListenerBase::EventListenerBase;

    void testRunStarting(const Catch::TestRunInfo& /*info*/) override
    {
        gui = std::make_unique<juce::ScopedJuceInitialiser_GUI>();
    }

    void testRunEnded(const Catch::TestRunStats& /*stats*/) override { gui.reset(); }

private:
    std::unique_ptr<juce::ScopedJuceInitialiser_GUI> gui;
};
} // namespace

CATCH_REGISTER_LISTENER(GuiTestSession)
