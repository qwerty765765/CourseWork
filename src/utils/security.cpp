#include "security.h"
#include <openssl/sha.h>
#include <iomanip>
#include <sstream>
#include <random>
#include <regex>

std::string Security::generate_salt() {
    const std::string chars = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dist(0, chars.size() - 1);
    
    std::string salt;
    for (int i = 0; i < 16; ++i) {
        salt += chars[dist(gen)];
    }
    return salt;
}

std::string Security::hash_password(const std::string& password, const std::string& salt) {
    std::string data = password + salt;
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(data.c_str()), data.size(), hash);
    
    std::stringstream ss;
    for (int i = 0; i < SHA256_DIGEST_LENGTH; ++i) {
        ss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(hash[i]);
    }
    return ss.str();
}

std::string Security::sanitize_input(const std::string& input) {
    std::string sanitized = input;
    std::string dangerous = "<>'\"&;";
    for (char& c : sanitized) {
        if (dangerous.find(c) != std::string::npos) {
            c = '_';
        }
    }
    return sanitized;
}

bool Security::validate_email(const std::string& email) {
    std::regex pattern(R"([a-zA-Z0-9._%+-]+@[a-zA-Z0-9.-]+\.[a-zA-Z]{2,})");
    return std::regex_match(email, pattern);
}
