#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include <functional>
#include <memory>
#include <utility>

// V0.9.9: Setlist controller lives in MainComponent, independent of the dialog.
struct SetlistState
{
    juce::Array<juce::File> songs;
    int currentIndex = -1;
    bool autoNext = false;
    juce::File extractedFolder;
    juce::Array<juce::File> oldExtractedFolders;
    ~SetlistState()
    {
        if (extractedFolder != juce::File())
            extractedFolder.deleteRecursively();
        for (const auto& old : oldExtractedFolders) old.deleteRecursively();
    }
};
class SetlistPanel final : public juce::Component, private juce::ListBoxModel
{
public:
    explicit SetlistPanel (std::shared_ptr<SetlistState> shared,
                           std::function<bool (const juce::File&, bool)> openSong)
        : state (std::move (shared)), songs (state->songs), onOpenSong (std::move (openSong))
    {
        addAndMakeVisible (title);
        title.setText ("SETLIST MODE – NEXT / AUTO", juce::dontSendNotification);
        title.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (36);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff17171c));
        list.setColour (juce::ListBox::outlineColourId, juce::Colour (0xff44444c));
        list.setOutlineThickness (1);
        setup (add, "ADD SONG", [this] { addSong(); });
        setup (remove, "REMOVE", [this] { changeSelection (-2); });
        setup (up, "MOVE UP", [this] { changeSelection (-1); });
        setup (down, "MOVE DOWN", [this] { changeSelection (1); });
        setup (save, "SAVE SETLIST", [this] { saveSetlist(); });
        setup (load, "LOAD SETLIST", [this] { loadSetlist(); });
        setup (open, "OPEN SELECTED", [this] { openIndex (list.getSelectedRow(), false); });
        setup (next, "NEXT SONG", [this]
        {
            const int base = state->currentIndex >= 0 ? state->currentIndex : list.getSelectedRow();
            openIndex (base + 1, true);
        });
        autoNextButton.setButtonText ("AUTO NEXT AT SONG END");
        autoNextButton.setToggleState (state->autoNext, juce::dontSendNotification);
        autoNextButton.onClick = [this] { state->autoNext = autoNextButton.getToggleState(); };
        addAndMakeVisible (autoNextButton);
        addAndMakeVisible (info);
        info.setText ("OPEN SELECTED loads; NEXT SONG starts next now; AUTO NEXT starts at natural song end. No crossfade.", juce::dontSendNotification);
        info.setJustificationType (juce::Justification::centredLeft);
        setSize (800, 520);
    }

    int getNumRows() override { return songs.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, songs.size())) return;
        g.fillAll (selected ? juce::Colour (0xff315a66) : (row % 2 == 0 ? juce::Colour (0xff222229) : juce::Colour (0xff292931)));
        g.setColour (songs.getReference (row).existsAsFile() ? juce::Colours::white : juce::Colours::orange);
        g.setFont (15.0f);
        g.drawText (juce::String (row + 1).paddedLeft ('0', 2) + "   " + songs.getReference (row).getFileNameWithoutExtension(),
                    10, 0, width - 20, height, juce::Justification::centredLeft);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        title.setBounds (r.removeFromTop (40));
        r.removeFromTop (8);
        auto footer = r.removeFromBottom (117);
        info.setBounds (footer.removeFromBottom (27));
        auto actions = footer.removeFromTop (42);
        const int w = actions.getWidth() / 4;
        save.setBounds (actions.removeFromLeft (w).reduced (3));
        load.setBounds (actions.removeFromLeft (w).reduced (3));
        open.setBounds (actions.removeFromLeft (w).reduced (3));
        next.setBounds (actions.reduced (3));
        autoNextButton.setBounds (footer.removeFromTop (35).reduced (3));
        auto controls = r.removeFromRight (155);
        controls.removeFromLeft (8);
        for (auto* b : { &add, &remove, &up, &down })
        {
            b->setBounds (controls.removeFromTop (46).reduced (2));
            controls.removeFromTop (5);
        }
        list.setBounds (r);
    }

private:
    juce::Label title, info;
    juce::ListBox list;
    std::shared_ptr<SetlistState> state;
    juce::Array<juce::File>& songs;
    juce::TextButton add, remove, up, down, save, load, open, next;
    juce::ToggleButton autoNextButton;
    std::unique_ptr<juce::FileChooser> chooser;
    std::function<bool (const juce::File&, bool)> onOpenSong;

    void openIndex (int index, bool startNow)
    {
        if (! juce::isPositiveAndBelow (index, songs.size()))
        { showMessage ("No next song in setlist."); return; }
        if (! songs.getReference(index).existsAsFile())
        { showMessage ("Missing song file: " + songs.getReference(index).getFileName()); return; }
        if (onOpenSong (songs.getReference(index), startNow))
        {
            state->currentIndex = index;
            redraw (index);
            showMessage ("Loaded: " + songs.getReference(index).getFileName());
        }
        else showMessage ("Could not load selected song.");
    }

    void setup (juce::TextButton& b, const juce::String& text, std::function<void()> f)
    {
        b.setButtonText (text);
        b.onClick = std::move (f);
        addAndMakeVisible (b);
    }
    void redraw (int selected)
    {
        list.updateContent();
        if (selected >= 0 && selected < songs.size()) list.selectRow (selected);
        list.repaint();
    }
    void showMessage (const juce::String& text)
    {
        info.setText (text, juce::dontSendNotification);
    }
    void addSong()
    {
        chooser = std::make_unique<juce::FileChooser> ("Add SkizoDroid song", juce::File(), "*.sklive");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe = juce::Component::SafePointer<SetlistPanel> (this)] (const juce::FileChooser& fc)
            {
                if (safe == nullptr) return;
                const auto f = fc.getResult();
                if (f.existsAsFile() && f.hasFileExtension ("sklive"))
                {
                    safe->songs.add (f);
                    safe->redraw (safe->songs.size() - 1);
                    safe->showMessage ("Song added: " + f.getFileName());
                }
            });
    }
    void changeSelection (int direction)
    {
        const int i = list.getSelectedRow();
        if (! juce::isPositiveAndBelow (i, songs.size())) return;
        if (direction == -2)
        {
            songs.remove (i);
            state->currentIndex = -1;
            redraw (juce::jmin (i, songs.size() - 1));
        }
        else
        {
            int j = i + direction;
            if (! juce::isPositiveAndBelow (j, songs.size())) return;
            songs.swap (i, j);
            if (state->currentIndex == i) state->currentIndex = j;
            else if (state->currentIndex == j) state->currentIndex = i;
            redraw (j);
        }
    }
    void saveSetlist()
    {
        chooser = std::make_unique<juce::FileChooser> ("Save self-contained setlist", juce::File(), "*.skset");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [safe = juce::Component::SafePointer<SetlistPanel> (this)] (const juce::FileChooser& fc)
            {
                if (safe == nullptr) return;
                auto dest = fc.getResult();
                if (dest == juce::File()) return;
                dest = dest.withFileExtension ("skset");
                if (safe->songs.isEmpty()) { safe->showMessage ("Add songs before saving."); return; }
                for (const auto& song : safe->songs)
                    if (! song.existsAsFile())
                    { safe->showMessage ("Missing song: " + song.getFileName()); return; }

                juce::XmlElement xml ("SKIZODROID_SETLIST");
                xml.setAttribute ("version", 2);
                xml.setAttribute ("autoNext", safe->state->autoNext);
                juce::ZipFile::Builder builder;
                for (int i = 0; i < safe->songs.size(); ++i)
                {
                    const auto& song = safe->songs.getReference (i);
                    const auto entry = "Songs/" + juce::String (i).paddedLeft ('0', 4) + ".sklive";
                    builder.addFile (song, 0, entry);
                    auto* x = xml.createNewChildElement ("SONG");
                    x->setAttribute ("entry", entry);
                    x->setAttribute ("name", song.getFileNameWithoutExtension());
                }
                auto manifest = juce::File::getSpecialLocation (juce::File::tempDirectory)
                    .getNonexistentChildFile ("SkizoDroidSetlistManifest", ".xml", false);
                if (! manifest.replaceWithText (xml.toString()))
                { safe->showMessage ("Cannot create setlist manifest."); return; }
                builder.addFile (manifest, 0, "setlist.xml");

                auto tmp = dest.getSiblingFile (dest.getFileName() + ".tmp");
                tmp.deleteFile();
                bool ok = false;
                {
                    juce::FileOutputStream out (tmp);
                    if (out.openedOk())
                    {
                        out.setPosition (0);
                        out.truncate();
                        ok = builder.writeToStream (out, nullptr);
                        out.flush();
                    }
                }
                manifest.deleteFile();
                if (! ok || tmp.getSize() <= 0)
                { tmp.deleteFile(); safe->showMessage ("Could not save setlist."); return; }
                if ((dest.existsAsFile() && ! dest.deleteFile()) || ! tmp.moveFileTo (dest))
                { tmp.deleteFile(); safe->showMessage ("Could not replace setlist file."); return; }
                safe->showMessage ("Portable concert saved: " + dest.getFileName());
            });
    }
    void loadSetlist()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open setlist", juce::File(), "*.skset");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe = juce::Component::SafePointer<SetlistPanel> (this)] (const juce::FileChooser& fc)
            {
                if (safe == nullptr) return;
                const auto f = fc.getResult();
                if (! f.existsAsFile()) return;

                // Version 2: one archive containing manifest plus every .sklive song.
                juce::ZipFile archive (f);
                const auto isPortable = archive.getNumEntries() > 0;
                juce::File unpacked;
                std::unique_ptr<juce::XmlElement> xml;
                if (isPortable)
                {
                    unpacked = juce::File::getSpecialLocation (juce::File::tempDirectory)
                        .getNonexistentChildFile ("SkizoDroidSetlist", "", true);
                    if (! unpacked.createDirectory())
                    { safe->showMessage ("Could not create extraction folder."); return; }
                    if (archive.uncompressTo (unpacked, true).failed())
                    { unpacked.deleteRecursively(); safe->showMessage ("Could not unpack concert."); return; }
                    xml = juce::XmlDocument::parse (unpacked.getChildFile ("setlist.xml"));
                }
                else
                    xml = juce::XmlDocument::parse (f); // Read older reference-only setlists.

                if (xml == nullptr || ! xml->hasTagName ("SKIZODROID_SETLIST"))
                { if (isPortable) unpacked.deleteRecursively(); safe->showMessage ("Invalid .skset file."); return; }
                juce::Array<juce::File> items;
                for (auto* song : xml->getChildIterator())
                {
                    if (! song->hasTagName ("SONG")) continue;
                    if (isPortable)
                    {
                        const auto entry = song->getStringAttribute ("entry");
                        if (! entry.startsWith ("Songs/") || entry.contains ("..") || ! entry.endsWithIgnoreCase (".sklive"))
                        { unpacked.deleteRecursively(); safe->showMessage ("Unsafe song entry."); return; }
                        auto file = unpacked.getChildFile (entry);
                        if (! file.existsAsFile())
                        { unpacked.deleteRecursively(); safe->showMessage ("Concert contains missing songs."); return; }
                        items.add (file);
                    }
                    else
                    {
                        auto relative = f.getParentDirectory().getChildFile (song->getStringAttribute ("relative"));
                        auto absolute = juce::File (song->getStringAttribute ("path"));
                        items.add (relative.existsAsFile() ? relative : absolute);
                    }
                }
                if (items.isEmpty())
                { if (isPortable) unpacked.deleteRecursively(); safe->showMessage ("Setlist is empty."); return; }
                // Keep previous extracted songs alive until the new concert is validated.
                auto previousFolder = safe->state->extractedFolder;
                safe->songs = std::move (items);
                safe->state->extractedFolder = unpacked;
                safe->state->currentIndex = -1;
                safe->state->autoNext = xml->getBoolAttribute ("autoNext", false);
                safe->autoNextButton.setToggleState (safe->state->autoNext, juce::dontSendNotification);
                safe->redraw (0);
                safe->showMessage (isPortable ? "Portable concert loaded." : "Legacy reference-only setlist loaded.");
                // If the previous concert had temporary extracted songs, they are no longer needed.
                if (previousFolder != juce::File() && previousFolder != unpacked)
                    safe->state->oldExtractedFolders.add (previousFolder);
            });
    }
};
