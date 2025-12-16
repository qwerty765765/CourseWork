#pragma once
#include <string>
#include <map>

class Auth {
public:
    static std::map<std::string, std::string> sessions; // Публичное поле
    
    static bool register_user(const std::string& username, 
                             const std::string& email, 
                             const std::string& password);
    
    static std::string login(const std::string& username, 
                            const std::string& password);
    
    static bool validate_session(const std::string& session_id);
    
    // Добавляем объявление logout
    static void logout(const std::string& session_id);
};
