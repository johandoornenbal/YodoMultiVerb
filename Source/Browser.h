#pragma once
#include "Processor.h"

class Browser final : public juce::Component, private juce::ListBoxModel {
public:
    explicit Browser(Processor& p): owner(p) {
        setComponentID("browser");
        for(auto* c:std::array<juce::Component*,8>{&search,&category,&formatFilter,&results,&loadEffect,&folder,&cancel,&standard})
            addAndMakeVisible(c);
        results.setModel(this);
        results.setRowHeight(46);
        results.setColour(juce::ListBox::backgroundColourId,style::ink);
        search.setTextToShowWhenEmpty("Search by name, company or category",style::muted);
        search.onTextChange=[this]{ filterEffects(); };
        search.onReturnKey=[this]{ loadEffectAt(results.getSelectedRow()); };
        search.onEscapeKey=[this]{ setVisible(false); };
        formatFilter.addItem("All formats",1);
        formatFilter.addItem("VST3",2);
       #if JUCE_MAC
        formatFilter.addItem("AudioUnit",3);
       #endif
        formatFilter.onChange=[this]{ refreshCategories(); };
        category.onChange=[this]{ filterEffects(); };
        loadEffect.onClick=[this]{ loadEffectAt(results.getSelectedRow()); };
        cancel.onClick=[this]{ setVisible(false); };
        standard.onClick=[this]{ open(slot); };
        folder.onClick=[this] {
            chooser=std::make_unique<juce::FileChooser>("Choose a VST3 folder");
            chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectDirectories,
                [safe=juce::Component::SafePointer<Browser>(this)](const auto& fc){
                    if(safe && safe->isVisible() && fc.getResult().isDirectory()) safe->open(safe->slot,fc.getResult());
                });
        };
    }
    ~Browser() override { results.setModel(nullptr); }
    void open(int index,juce::File directory={}) {
        slot=index;
        const auto home=juce::File::getSpecialLocation(juce::File::userHomeDirectory);
        #if JUCE_MAC
        const auto tags=home.getChildFile("Library/Application Support/REAPER");
       #else
        const auto tags=home.getChildFile(".config/REAPER");
       #endif
        entries=effects::discover(*owner.rack.formats,directory,tags);
        formatFilter.setSelectedId(directory.isDirectory()?2:1,juce::dontSendNotification);
        formatFilter.setEnabled(!directory.isDirectory());
        search.clear();
        refreshCategories();
        setVisible(true); toFront(false);
        if(isShowing()) search.grabKeyboardFocus();
    }
    void resized() override {
        search.setBounds(24,62,495,34);
        formatFilter.setBounds(530,62,156,34);
        category.setBounds(698,62,206,34);
        results.setBounds(24,110,880,478);
        folder.setBounds(24,604,195,32); standard.setBounds(228,604,130,32);
        cancel.setBounds(634,604,116,32); loadEffect.setBounds(760,604,144,32);
    }
    void paint(juce::Graphics& g) override {
        g.setColour(style::ink); g.fillRoundedRectangle(getLocalBounds().toFloat(),12);
        g.setColour(style::gold); g.setFont(juce::FontOptions(20.f));
        g.drawText("Browse Effects   /   Reverb "+juce::String(slot+1),24,13,700,34,juce::Justification::left);
    }
    void paintOverChildren(juce::Graphics& g) override {
        if(rows.empty()) {
            g.setColour(style::cream);
            g.drawText("No matching effects. Try another filter or choose a VST3 folder.",results.getBounds(),juce::Justification::centred);
        }
    }
private:
    Processor& owner;
    int slot=0;
    juce::TextEditor search;
    juce::ComboBox category,formatFilter;
    juce::ListBox results;
    juce::TextButton loadEffect{"Load Effect"},cancel{"Cancel"},folder{"Browse VST3 Folder..."},standard{"Rescan System"};
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<effects::Entry> entries;
    std::vector<size_t> rows;
    bool matchesFormat(const effects::Entry& entry) const
    {
        return formatFilter.getSelectedId() <= 1 || entry.format->getName() == formatFilter.getText();
    }

    void refreshCategories()
    {
        juce::StringArray categories;
        for (const auto& entry : entries)
            if (matchesFormat(entry))
                categories.addArray(entry.categories);
        categories.removeDuplicates(true);
        categories.sort(true);
        category.clear(juce::dontSendNotification);
        category.addItem("All categories", 1);
        category.addItemList(categories, 2);
        category.setSelectedId(1, juce::dontSendNotification);
        filterEffects();
    }

    void filterEffects()
    {
        auto words = juce::StringArray::fromTokens(search.getText().trim(), false);
        words.removeEmptyStrings();
        rows.clear();
        for (size_t i = 0; i < entries.size(); ++i)
        {
            const auto& entry = entries[i];
            if (matchesFormat(entry)
                && (category.getSelectedId() <= 1 || entry.categories.contains(category.getText(), true))
                && effects::matches(entry, words))
                rows.push_back(i);
        }
        results.deselectAllRows();
        results.updateContent();
        if (!rows.empty())
            results.selectRow(0, true);
        loadEffect.setEnabled(!rows.empty());
        repaint();
    }

    int getNumRows() override { return static_cast<int>(rows.size()); }

    void paintListBoxItem(int row, juce::Graphics& graphics, int width, int height, bool selected) override
    {
        if (!juce::isPositiveAndBelow(row, getNumRows()))
            return;
        const auto index = rows[static_cast<size_t>(row)];
        graphics.fillAll(selected ? style::ink.brighter(0.15f) : style::ink);
        auto area = juce::Rectangle<int>(0, 0, width, height).reduced(9, 3);
        graphics.setColour(selected ? style::gold : style::cream);
        graphics.setFont(juce::FontOptions(15.0f));
        juce::String name, detail;
        {
            const auto& entry = entries[index];
            name = entry.name;
            juce::StringArray details { entry.format->getName(), entry.company, entry.categories.joinIntoString(", ") };
            details.removeEmptyStrings();
            detail = details.joinIntoString("  |  ");
        }
        graphics.drawFittedText(name, area.removeFromTop(20), juce::Justification::centredLeft, 1);
        graphics.setColour(style::cream.withAlpha(0.75f));
        graphics.setFont(juce::FontOptions(12.0f));
        graphics.drawFittedText(detail, area, juce::Justification::centredLeft, 1);
    }

    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override { loadEffectAt(row); }
    void returnKeyPressed(int row) override { loadEffectAt(row); }
    void loadEffectAt(int row) {
        if(juce::isPositiveAndBelow(row,getNumRows()) && !owner.isBlind()) pickEffect(entries[rows[row]]);
    }
    void pickEffect(const effects::Entry& entry)
    {
        if (entry.format->getName() == "AudioUnit")
        {
            juce::PluginDescription description;
            description.name = entry.name;
            description.manufacturerName = entry.company;
            description.pluginFormatName = entry.format->getName();
            description.fileOrIdentifier = entry.identifier;
            setVisible(false);
            owner.install(slot,description);
            return;
        }
        juce::OwnedArray<juce::PluginDescription> discovered;
        entry.format->findAllTypesForFile(discovered, entry.identifier);
        std::vector<juce::PluginDescription> effects;
        for (const auto* description : discovered)
            if (!description->isInstrument && description->name != JucePlugin_Name)
                effects.push_back(*description);
        if (effects.empty())
        {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "Open effect",
                "This file did not expose a compatible audio effect.");
            return;
        }
        const auto match = std::find_if(effects.begin(), effects.end(), [&entry](const auto& effect)
        {
            return effect.name == entry.name;
        });
        if (effects.size() == 1 || match != effects.end())
        {
            setVisible(false);
            owner.install(slot,match == effects.end() ? effects.front() : *match);
            return;
        }
        juce::PopupMenu menu;
        for (size_t i = 0; i < effects.size(); ++i)
            menu.addItem(static_cast<int>(i + 1), effects[i].name);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&loadEffect),
            [safe = juce::Component::SafePointer<Browser>(this), effects = std::move(effects)](int id)
            {
                if (safe && id > 0 && !safe->owner.isBlind())
                {
                    safe->setVisible(false);
                    safe->owner.install(safe->slot,effects[static_cast<size_t>(id - 1)]);
                }
            });
    }
};
