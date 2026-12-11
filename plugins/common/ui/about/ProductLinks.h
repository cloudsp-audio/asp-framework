#pragma once

namespace analog::about::links {

// A menu item whose link is empty is hidden. Per-plugin links (updates, report a problem,
// online manual) come from the device editor (TopBarConfig).
inline constexpr const char *websiteUrl = "https://github.com/cloudsp-audio";
// An editable page, so a new donation link never needs a plugin rebuild.
inline constexpr const char *supportUrl =
    "https://github.com/cloudsp-audio/.github/blob/main/SUPPORT.md";

} // namespace analog::about::links
