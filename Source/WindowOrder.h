#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace windowOrder {
#if JUCE_MAC
void attach(juce::Component& editor, juce::Component* owner);
bool attached(juce::Component& editor, juce::Component& owner);
#else
inline void attach(juce::Component& editor, juce::Component* owner) {
    if(owner) editor.setAlwaysOnTop(true);
}
inline bool attached(juce::Component& editor, juce::Component&) {
    return editor.isAlwaysOnTop();
}
#endif
}
