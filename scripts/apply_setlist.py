#!/usr/bin/env python3
"""Apply V0.9.8 Setlist UI integration during CI build.
Fails closed if source layout changed; leaves the audio engine untouched.
"""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
hp = root / 'Source' / 'MainComponent.h'
cp = root / 'Source' / 'MainComponent.cpp'
h = hp.read_text(encoding='utf-8')
c = cp.read_text(encoding='utf-8')


def replace_once(text, anchor, repl, name):
    occurrences = text.count(anchor)
    if occurrences != 1:
        raise RuntimeError(f'{name}: expected anchor once, found {occurrences}: {anchor[:80]}')
    return text.replace(anchor, repl, 1)


if 'setlistModeButton' in h or 'setlistModeButton' in c:
    print('Setlist integration already present; nothing changed.')
    raise SystemExit(0)

h = replace_once(h,
    '#include <juce_audio_utils/juce_audio_utils.h>',
    '#include <juce_audio_utils/juce_audio_utils.h>\n#include "SetlistPanel.h"',
    'MainComponent.h Setlist include')

h = replace_once(h,
    '    juce::TextButton songModeButton { "SONG" };',
    '    juce::TextButton songModeButton { "SONG" };\n    juce::TextButton setlistModeButton { "SETLIST" };\n    std::shared_ptr<SetlistState> setlistState = std::make_shared<SetlistState>();\n    bool openSetlistSong (const juce::File& file, bool startNow);\n    void openNextSetlistSong();\n    void handleSetlistSongEnd();',
    'MainComponent.h controls')

c = replace_once(c,
    '#include "MainComponent.h"',
    '#include "MainComponent.h"\n#include "SetlistPanel.h"',
    'MainComponent.cpp includes')

c = replace_once(c,
    '    songModeButton.onClick = [this] { setPerformanceMode (true); };',
    '''    songModeButton.onClick = [this] { setPerformanceMode (true); };
    setlistModeButton.onClick = [safeMain = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safeMain == nullptr) return;
        juce::DialogWindow::LaunchOptions options;
        options.dialogTitle = "SkizoDroid Live - SETLIST MODE";
        options.dialogBackgroundColour = juce::Colour::fromRGB (22, 22, 26);
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.content.setOwned (new SetlistPanel (safeMain->setlistState,
            [safeMain] (const juce::File& file, bool startNow) -> bool
            {
                return safeMain != nullptr && safeMain->openSetlistSong (file, startNow);
            }));
        options.launchAsync();
    };''',
    'MainComponent.cpp button callback')

c = replace_once(c,
    '                           &playButton, &stopButton, &patternModeButton, &songModeButton })',
    '                           &playButton, &stopButton, &patternModeButton, &songModeButton, &setlistModeButton })',
    'MainComponent.cpp visible buttons')

c = replace_once(c,
    '    songModeButton.setBounds (menuRow.removeFromLeft (70).reduced (2));',
    '    songModeButton.setBounds (menuRow.removeFromLeft (70).reduced (2));\n    setlistModeButton.setBounds (menuRow.removeFromLeft (88).reduced (2));',
    'MainComponent.cpp layout')


# Hook the existing Song Mode natural final boundary. UI thread performs any file I/O.
c = replace_once(c,
    'if (safe != nullptr) safe->stopAll();',
    'if (safe != nullptr) safe->handleSetlistSongEnd();',
    'MainComponent.cpp natural song end')

c += r'''

bool MainComponent::openSetlistSong (const juce::File& file, bool startNow)
{
    if (! file.existsAsFile()) return false;
    stopAll();
    preloadPool.removeAllJobs (true, 10000);
    clearAudioBanks();
    if (! unpackProjectToWorkingFolder (file))
    {
        statusLabel.setText ("COULD NOT OPEN SETLIST SONG", juce::dontSendNotification);
        return false;
    }
    projectFile = file;
    rememberDirectory (file);
    updateProjectLabel();
    updateStatus();
    if (startNow)
    {
        setPerformanceMode (true);
        startPlayback();
    }
    return true;
}

void MainComponent::openNextSetlistSong()
{
    if (setlistState == nullptr) return;
    const int nextIndex = setlistState->currentIndex + 1;
    if (! juce::isPositiveAndBelow (nextIndex, setlistState->songs.size()))
    {
        stopAll();
        return;
    }
    if (openSetlistSong (setlistState->songs.getReference (nextIndex), true))
        setlistState->currentIndex = nextIndex;
}

void MainComponent::handleSetlistSongEnd()
{
    // Called only from the existing musical end boundary, on the message thread.
    if (setlistState != nullptr && setlistState->autoNext
        && juce::isPositiveAndBelow (setlistState->currentIndex + 1, setlistState->songs.size()))
        openNextSetlistSong();
    else
        stopAll();
}
'''

hp.write_text(h, encoding='utf-8')
cp.write_text(c, encoding='utf-8')
print('Setlist portable concert + Next Song + Auto Next integrated')
