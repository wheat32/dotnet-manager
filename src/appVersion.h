#pragma once

#include <QString>

// Reads the version metadata baked into the binary as :/version.json, so the
// number lives in one place instead of being duplicated across the About
// dialog, the window title and any packaging metadata.
namespace AppVersion
{
QString version();
bool isPrerelease();
// "0.1.0" or "0.1.0 (pre-release)".
QString displayVersion();
} // namespace AppVersion
