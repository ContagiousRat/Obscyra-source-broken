// lang: C++, file: auth.hpp, target: Windows 11, MSVC
// Local credential gate.
// Returns true  → credentials valid, proceed.
// Returns false → user closed window or failed, exit.
#pragma once

namespace auth {
    bool check();
}