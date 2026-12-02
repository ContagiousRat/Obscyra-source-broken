// Obscyra account authentication.
#pragma once

#include <string>

namespace auth
{
    // Opens the Obscyra sign-in window and validates credentials against
    // https://obscyra-accounts.onrender.com/api/login.
    // Returns true only when the server confirms a successful login.
    bool login(const std::string& username, const std::string& password, std::string& errorMessage);
    bool check();
}
