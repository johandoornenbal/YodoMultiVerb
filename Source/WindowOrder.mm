#import <AppKit/AppKit.h>
#include "WindowOrder.h"

namespace windowOrder {
static NSWindow* windowFor(juce::Component* component) {
    if(component)
        if(auto* peer=component->getPeer())
            return [(__bridge NSView*)peer->getNativeHandle() window];
    return nil;
}

void attach(juce::Component& editor, juce::Component* owner) {
    auto* child=windowFor(&editor);
    auto* parent=windowFor(owner);
    if(!child || child==parent || child.parentWindow==parent) return;
    if(auto* previous=child.parentWindow)
        [previous removeChildWindow:child];
    // The host may pin its FX chain. Use that actual window as the parent
    // so clicking the mixer cannot raise it above the hosted controls.
    if(parent) [parent addChildWindow:child ordered:NSWindowAbove];
}

bool attached(juce::Component& editor, juce::Component& owner) {
    auto* child=windowFor(&editor);
    return child && child.parentWindow && child.parentWindow==windowFor(&owner);
}
}
