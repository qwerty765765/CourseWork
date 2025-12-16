#pragma once
#include <string>

class Security {
public:
    static std::string hash_password(const std::string& password, const std::string& salt);
    
    static std::string generate_salt();
    
    static std::string sanitize_input(const std::string& input);  // Изменено с sanitize
    
    static bool validate_email(const std::string& email);
};
