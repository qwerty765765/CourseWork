#pragma once
#include <pqxx/pqxx>
#include <memory>
#include <mutex>

class Database {
private:
    static Database* instance;
    static std::mutex mutex;
    std::unique_ptr<pqxx::connection> conn;
    
    Database() = default;
    
public:
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;
    
    // Только объявления, без реализаций
    static Database& getInstance();
    void initialize(const std::string& connection_string);
    pqxx::connection* get_connection();
    
    template<typename... Args>
    pqxx::result execute_query(const std::string& query, Args... args) {
        std::lock_guard<std::mutex> lock(mutex);
        if (!conn || !conn->is_open()) {
            throw std::runtime_error("Database connection is not open");
        }
        
        pqxx::work txn(*conn);
        auto result = txn.exec_params(query, args...);
        txn.commit();
        return result;
    }
};
