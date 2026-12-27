// EXCERPT - not a standalone file.
// From: src\main.cpp (copied 2026-10-27). How Aether starts and stops the skin changer.

// line 29
#include <features/misc/SkinChanger.h>
// line 172
skinchanger::load_preview_catalog();
// line 321
std::thread(skinchanger::run).detach();      debug::ok("skin changer thread running");
// line 371
skinchanger::shutdown();
