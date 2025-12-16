#include "database.h"
#include <iostream>
#include <stdexcept>

// Определения статических членов
Database* Database::instance = nullptr;
std::mutex Database::mutex;

Database& Database::getInstance() {
    std::lock_guard<std::mutex> lock(mutex);
    if (instance == nullptr) {
        instance = new Database();
    }
    return *instance;
}

void Database::initialize(const std::string& connection_string) {
    try {
        // Добавляем параметр кодировки UTF-8
        std::string conn_string = connection_string;
        if (conn_string.find("?") == std::string::npos) {
            conn_string += "?client_encoding=UTF8";
        } else {
            conn_string += "&client_encoding=UTF8";
        }
        
        std::cout << "Connecting to database with string: " << conn_string << std::endl;
        
        conn = std::make_unique<pqxx::connection>(conn_string);
        
        if (conn->is_open()) {
            std::cout << "Connected to database: " << conn->dbname() << std::endl;
            
            // Устанавливаем кодировку UTF-8 для соединения
            pqxx::work txn(*conn);
            txn.exec("SET client_encoding TO 'UTF8'");
            txn.commit();
            
        } else {
            throw std::runtime_error("Failed to connect to database");
        }
        
    } catch (const std::exception& e) {
        std::cerr << "Database connection error: " << e.what() << std::endl;
        throw;
    }
}

pqxx::connection* Database::get_connection() {
    if (!conn || !conn->is_open()) {
        throw std::runtime_error("Database connection is not available");
    }
    return conn.get();
}
