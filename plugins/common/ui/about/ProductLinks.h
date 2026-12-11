#pragma once

namespace analog::about::links {

// A menu item whose link is empty is hidden. Per-plugin links (updates, support, report a
// problem) come from the device editor (TopBarConfig::repositoryUrl), as does the manual's
// file name (TopBarConfig::manualFileName).
inline constexpr const char *websiteUrl = "https://github.com/cloudsp-audio";

} // namespace analog::about::links
