// sideman-editor-preview: the plugin window, built from the plugin's own processor and editor in an app, for the
// owner's review and the T7 renders. A development tool, never shipped. It uses the engine that is running (the
// discovery file in the per-user folders), as the plugin does when another instance started it.
//
//   sideman-editor-preview                 opens the window
//   sideman-editor-preview --render PNG    opens it, waits for the engine and the suggestions, writes it at 200 %
//   … --settings                           opens Settings first
//   … --guide                              opens the "How to describe a part" guide first
//   … --takes FOLDER                       restores the WAV files in FOLDER as takes (the first one selected)
//   … --song WAV                           restores WAV as the song, at 100 BPM in 4/4, E minor (the song card)
//   … --size WxH                           opens the window at this size (UX_SPEC §3.4: narrow and short windows)
//   … --use WAV                            uses WAV as a dropped song: it is analysed (the Analysing state)
//   … --track NAME                         reports NAME as the track's name (a new Sideman's instrument)
//   … --description TEXT                   writes TEXT as the description
//   … --press TITLE                        presses the button titled TITLE once it is enabled; given again, the next
//                                          button after it (e.g. --press Polish: the offered changes); a title ending
//                                          in "*" matches the titles that start with the rest
//   … --wait SECONDS                       renders after this long instead of 8 s
//   … --scale FACTOR                       renders at this scale instead of 2 (UX_SPEC §3.1: 0.75 to 2)

#include "SidemanProcessor.h"
#include "common/Json.h"
#include "common/StorageLocations.h"
#include "common/TakeStore.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <optional>
#include <vector>

namespace
{
constexpr int settleMs = 8000;

// The button labelled `label` that is on screen anywhere in `root`; a label ending in "*" matches the labels that start
// with the rest ("Download*" for "Download 4.4 GB").
juce::Button* findButton(juce::Component& root, const juce::String& label)
{
    const bool prefix = label.endsWithChar('*');
    const auto wanted = prefix ? label.dropLastCharacters(1) : label;
    const auto matches = [prefix, &wanted](const juce::String& text)
    {
        return prefix ? text.startsWith(wanted) : text == wanted;
    };
    std::vector<juce::Component*> pending{&root};
    while (!pending.empty())
    {
        auto* component = pending.back();
        pending.pop_back();
        if (auto* button = dynamic_cast<juce::Button*>(component);
            button != nullptr && button->isShowing()
            && (matches(button->getTitle()) || matches(button->getButtonText())))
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
        if (const auto sizeAt = arguments.indexOf("--size"); sizeAt >= 0)
        {
            const auto& size = arguments[sizeAt + 1];
            if (auto* editor = window->getContentComponent())
                editor->setSize(size.upToFirstOccurrenceOf("x", false, false).getIntValue(),
                                size.fromFirstOccurrenceOf("x", false, false).getIntValue());
        }
        window->setResizable(true, false);
        window->centreWithSize(window->getWidth(), window->getHeight());
        window->setVisible(true);
        const auto argument = [&arguments](const char* name) -> std::optional<juce::File>
        {
            const auto at = arguments.indexOf(name);
            if (at < 0)
                return std::nullopt;
            return juce::File::getCurrentWorkingDirectory().getChildFile(arguments[at + 1].unquoted());
        };
        if (const auto takes = argument("--takes"), song = argument("--song"); takes || song)
            restore(takes, song);
        auto& session = processor->model();
        if (const auto use = argument("--use"))
            static_cast<void>(session.useFile(*use));
        // The host's name for Sideman's track (UX_SPEC §6.6), as hosts report it.
        if (const auto trackAt = arguments.indexOf("--track"); trackAt >= 0)
        {
            juce::AudioProcessor::TrackProperties properties;
            properties.name = arguments[trackAt + 1].unquoted();
            processor->updateTrackProperties(properties);
        }
        if (const auto descriptionAt = arguments.indexOf("--description"); descriptionAt >= 0)
            session.setDescription(arguments[descriptionAt + 1].unquoted().toStdString());
        if (arguments.contains("--settings"))
        {
            if (auto* settings = findButton(*window->getContentComponent(), "Settings"))
                settings->triggerClick();
        }
        if (arguments.contains("--guide"))
        {
            if (auto* guide = findButton(*window->getContentComponent(), "How to describe a part"))
                guide->triggerClick();
        }
        juce::StringArray presses;
        for (int i = 0; i + 1 < arguments.size(); ++i)
        {
            if (arguments[i] == "--press")
                presses.add(arguments[i + 1].unquoted());
        }
        pressInTurn(presses);
        const auto at = arguments.indexOf("--render");
        if (at < 0)
            return;
        const auto image = juce::File::getCurrentWorkingDirectory().getChildFile(arguments[at + 1].unquoted());
        const auto waitAt = arguments.indexOf("--wait");
        const int settle = waitAt >= 0 ? arguments[waitAt + 1].getIntValue() * 1000 : settleMs;
        const auto scaleAt = arguments.indexOf("--scale");
        const float scale = scaleAt >= 0 ? arguments[scaleAt + 1].getFloatValue() : 2.0f;
        juce::Timer::callAfterDelay(
            settle,
            [this, image, scale]
            {
                auto* editor = window->getContentComponent();
                const auto snapshot = editor->createComponentSnapshot(editor->getLocalBounds(), true, scale);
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
    // Presses the buttons titled `titles` in turn, each once it is shown and enabled (the engine ready), checking twice
    // a second.
    void pressInTurn(juce::StringArray titles)
    {
        if (titles.isEmpty())
            return;
        juce::Timer::callAfterDelay(500,
                                    [this, titles]() mutable
                                    {
                                        auto* button = findButton(*window->getContentComponent(), titles[0]);
                                        if (button != nullptr && button->isEnabled())
                                        {
                                            button->triggerClick();
                                            titles.remove(0);
                                        }
                                        pressInTurn(titles);
                                    });
    }

    // Each WAV in `folder` as a take of its file's name (an instrument), and `song` as the song, as a saved project
    // would bring them back: the takes are copied into the project's kept takes, where the engine reads them.
    void restore(const std::optional<juce::File>& folder, const std::optional<juce::File>& song)
    {
        juce::Array<juce::File> files;
        if (folder)
            files = folder->findChildFiles(juce::File::findFiles, false, "*.wav");
        files.sort();
        if (const auto storage = sideman::StorageLocations::resolve(sideman::processEnvironment());
            storage.ok() && !files.isEmpty())
        {
            const auto kept = sideman::TakeStore(storage.value(), "editor-preview").keptFolder();
            static_cast<void>(kept.createDirectory());
            for (auto& file : files)
            {
                const auto copy = kept.getChildFile(file.getFileName());
                if (file.copyFileTo(copy))
                    file = copy;
            }
        }
        sideman::SessionState state{.projectId = "editor-preview",
                                    .songJson = std::nullopt,
                                    .takes = {},
                                    .activeTakeId = std::nullopt,
                                    .embedTakes = false,
                                    .embedded = {}};
        for (const auto& file : files)
        {
            const auto reader = std::unique_ptr<juce::AudioFormatReader>(formats().createReaderFor(file));
            const double seconds =
                reader != nullptr ? static_cast<double>(reader->lengthInSamples) / reader->sampleRate : 0.0;
            state.takes.push_back({.id = file.getFileNameWithoutExtension().toStdString(),
                                   .file = file.getFullPathName().toStdString(),
                                   .sha256 = {},
                                   .startSeconds = 0.0,
                                   .startQuarterNotes = 0.0,
                                   .lengthSeconds = seconds,
                                   .instrument = file.getFileNameWithoutExtension().toStdString(),
                                   .captionUsed = "warm fingerstyle electric bass, locked to the kick",
                                   .seed = 1,
                                   .quality = "good",
                                   .bpm = 120.0,
                                   .timeSignature = "4/4",
                                   .keyscale = {},
                                   .created = {},
                                   .notes = {}});
        }
        if (!state.takes.empty())
            state.activeTakeId = state.takes.front().id;
        if (song)
        {
            const auto reader = std::unique_ptr<juce::AudioFormatReader>(formats().createReaderFor(*song));
            const double seconds =
                reader != nullptr ? static_cast<double>(reader->lengthInSamples) / reader->sampleRate : 0.0;
            const sideman::json::Writer writer;
            auto root = writer.root();
            root.set("file", song->getFullPathName().toStdString())
                .set("source", "file")
                .set("name", song->getFileName().toStdString())
                .set("start_s", 0.0)
                .set("duration_s", seconds)
                .set("bpm", 100.0)
                .set("numerator", 4)
                .set("denominator", 4)
                .set("keyscale", "E minor")
                .set("key_confidence", 0.9)
                .set("caption", "melodic, bright synth-pop")
                .set("instrument", "bass");
            root.setArray("genres").append("synth-pop");
            state.songJson = writer.toString();
        }
        processor->model().restore(state);
    }

    static juce::AudioFormatManager& formats()
    {
        static juce::AudioFormatManager manager;
        if (manager.getNumKnownFormats() == 0)
            manager.registerBasicFormats();
        return manager;
    }

    std::unique_ptr<sideman::SidemanProcessor> processor;
    std::unique_ptr<juce::DocumentWindow> window;
};
} // namespace

// JUCE's application entry point casts argv to const char** (Clang's -Wcast-qual); the cast is JUCE's own.
JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE("-Wcast-qual")
START_JUCE_APPLICATION(PreviewApplication)
JUCE_END_IGNORE_WARNINGS_GCC_LIKE
