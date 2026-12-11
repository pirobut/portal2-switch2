// Switch 2: neither macOS nor iOS. Desktop GL (OunceVK) as on macOS, so the
// !TARGET_OS_IPHONE GL paths apply; Cocoa/UIKit paths are excluded by
// __SWITCH__ checks where macOS-only code sits under !TARGET_OS_IPHONE.
#pragma once
#define TARGET_OS_IPHONE 0
#define TARGET_OS_IOS 0
#define TARGET_OS_OSX 0
#define TARGET_OS_MAC 0
#define TARGET_OS_SIMULATOR 0
