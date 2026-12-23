// macOS: System Settings → Accessibility → Display → Reduce motion (UX_SPEC §12).
#import <AppKit/AppKit.h>

namespace sideman::ui
{
bool macPrefersReducedMotion();

bool macPrefersReducedMotion()
{
    return [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldReduceMotion] == YES;
}
} // namespace sideman::ui
