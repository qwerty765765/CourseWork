#include "auth.h"
#include "../database/database.h" 
#include "../utils/security.h" 
#include <pqxx/pqxx>
#include <random>
#include <iostream>

std::map<std::string, std::string> Auth::sessions;

std::string generate_session_id() {
    const std::string chars = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dist(0, chars.size() - 1);
    
    std::string session_id;
    for (int i = 0; i < 32; ++i) {
        session_id += chars[dist(gen)];
    }
    return session_id;
}

bool Auth::register_user(const std::string& username, 
                        const std::string& email, 
                        const std::string& password) {
    try {
        std::cout << "Регистрация пользователя: " << username << std::endl;
        
        auto* conn = Database::getInstance().get_connection();
        if (!conn || !conn->is_open()) {
            std::cerr << "Нет соединения с БД или соединение закрыто" << std::endl;
            return false;
        }
        
        // Проверяем, существует ли пользователь с таким username или email
        pqxx::work txn(*conn);
        auto check_result = txn.exec_params(
            "SELECT id FROM users WHERE username = $1 OR email = $2",
            username, email
        );
        
        if (!check_result.empty()) {
            std::cout << "Пользователь с таким именем или email уже существует" << std::endl;
            return false;
        }
        
        std::string salt = Security::generate_salt();
        std::string hash = Security::hash_password(password, salt);
        
        std::cout << "Соль: " << salt << std::endl;
        std::cout << "Хеш пароля: " << hash << std::endl;
        
        txn.exec_params(
            "INSERT INTO users (username, email, password_hash, salt) VALUES ($1, $2, $3, $4)",
            username, email, hash, salt
        );
        txn.commit();
        
        std::cout << "Пользователь зарегистрирован успешно" << std::endl;
        return true;
    } catch (const std::exception& e) {
        std::cerr << "Ошибка регистрации: " << e.what() << std::endl;
        return false;
    }
}

std::string Auth::login(const std::string& username, const std::string& password) {
    try {
        std::cout << "Вход пользователя: " << username << std::endl;
        
        auto* conn = Database::getInstance().get_connection();
        if (!conn || !conn->is_open()) {
            std::cerr << "Нет соединения с БД или соединение закрыто" << std::endl;
            return "";
        }
        
        pqxx::work txn(*conn);
        auto result = txn.exec_params(
            "SELECT id, password_hash, salt FROM users WHERE username = $1 OR email = $1",
            username
        );
        
        if (result.empty()) {
            std::cout << "Пользователь не найден: " << username << std::endl;
            return "";
        }
        
        int user_id = result[0][0].as<int>();
        std::string stored_hash = result[0][1].as<std::string>();
        std::string salt = result[0][2].as<std::string>();
        
        std::cout << "Найден пользователь ID: " << user_id << std::endl;
        std::cout << "Соль из БД: " << salt << std::endl;
        std::cout << "Хеш из БД: " << stored_hash << std::endl;
        
        std::string input_hash = Security::hash_password(password, salt);
        std::cout << "Хеш введенного пароля: " << input_hash << std::endl;
        
        if (input_hash == stored_hash) {
            std::string session_id = generate_session_id();
            sessions[session_id] = username;
            
            // Обновляем время последнего входа
            txn.exec_params(
                "UPDATE users SET last_login = CURRENT_TIMESTAMP WHERE id = $1",
                user_id
            );
            txn.commit();
            
            std::cout << "Вход успешен, создана сессия: " << session_id << std::endl;
            return session_id;
        } else {
            std::cout << "Неверный пароль для пользователя: " << username << std::endl;
        }
        
        return "";
    } catch (const std::exception& e) {
        std::cerr << "Ошибка входа: " << e.what() << std::endl;
        return "";
    }
}

bool Auth::validate_session(const std::string& session_id) {
    if (session_id.empty()) {
        return false;
    }
    
    bool valid = sessions.find(session_id) != sessions.end();
    std::cout << "Проверка сессии " << session_id << ": " << (valid ? "валидна" : "не валидна") << std::endl;
    return valid;
}

// Новый метод для удаления сессии
void Auth::logout(const std::string& session_id) {
    if (!session_id.empty()) {
        auto it = sessions.find(session_id);
        if (it != sessions.end()) {
            sessions.erase(it);
            std::cout << "Сессия удалена: " << session_id << std::endl;
        }
    }
}
