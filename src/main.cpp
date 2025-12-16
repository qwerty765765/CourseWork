#include <iostream>
#include <csignal>
#include <atomic>
#include <thread>
#include <cstdlib>
#include "server/server.h"
#include "database/database.h"
#include <filesystem>

namespace fs = std::filesystem;

std::atomic<bool> running(true);

void signal_handler(int signal) {
    (void)signal;
    std::cout << "\nЗавершение работы..." << std::endl;
    running = false;
}

int main() {
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    try {
        std::cout << "=== Запуск медицинской системы ===" << std::endl;
        
        // Создаем папку для загрузок если ее нет
        try {
            if (!fs::exists("uploads")) {
                if (fs::create_directories("uploads")) {
                    std::cout << "✓ Папка для загрузок создана: ./uploads/" << std::endl;
                    
                    // Даем права на запись (для Linux/Unix)
                    #ifdef __linux__
                    (void)system("chmod 777 uploads 2>/dev/null");
                    #endif
                }
            }
            
            // Создаем подпапки
            fs::create_directories("uploads/images");
            fs::create_directories("uploads/documents");
            fs::create_directories("uploads/temp");
            
            #ifdef __linux__
            (void)system("chmod 777 uploads/* 2>/dev/null");
            #endif
            
            std::cout << "✓ Структура папок для загрузок готова" << std::endl;
            
        } catch (const std::exception& e) {
            std::cout << "⚠ Ошибка при создании папок: " << e.what() << std::endl;
            std::cout << "⚠ Загрузка файлов может не работать" << std::endl;
        }
        
        // Пытаемся подключиться к БД
        try {
            // Используем переменную окружения из docker-compose.yml
            // или fallback на localhost для локальной разработки
            const char* db_url = std::getenv("DATABASE_URL");
            std::string connection_string;
            
            if (db_url != nullptr) {
                connection_string = db_url;
                std::cout << "✓ Используем DATABASE_URL из переменных окружения" << std::endl;
                std::cout << "  Хост: " << connection_string << std::endl;
            } else {
                // Пробуем получить хост из отдельной переменной
                const char* db_host = std::getenv("DB_HOST");
                if (db_host != nullptr) {
                    connection_string = "postgresql://medical_user:secure_password_123@" + 
                                      std::string(db_host) + ":5432/medical_db";
                    std::cout << "✓ Используем DB_HOST: " << db_host << std::endl;
                } else {
                    // Fallback для локальной разработки
                    connection_string = "postgresql://medical_user:secure_password_123@localhost:5432/medical_db";
                    std::cout << "⚠ DATABASE_URL не найден, используем localhost" << std::endl;
                }
            }
            
            // Добавляем параметр кодировки UTF-8 если его нет
            if (connection_string.find("?") == std::string::npos) {
                connection_string += "?client_encoding=UTF8";
            } else {
                connection_string += "&client_encoding=UTF8";
            }
            
            std::cout << "  Подключаемся с строкой: " << connection_string << std::endl;
            
            Database::getInstance().initialize(connection_string);
            std::cout << "✓ База данных подключена" << std::endl;
            
            try {
                auto* conn = Database::getInstance().get_connection();
                
                // Проверяем основные таблицы
                {
                    pqxx::work txn(*conn);
                    auto result = txn.exec("SELECT COUNT(*) FROM information_schema.tables WHERE table_schema = 'public'");
                    int table_count = result[0][0].as<int>();
                    std::cout << "✓ Найдено таблиц в БД: " << table_count << std::endl;
                    txn.commit();
                }
                
                // Проверяем таблицу patients
                {
                    pqxx::work txn(*conn);
                    auto result = txn.exec("SELECT COUNT(*) FROM patients");
                    int patient_count = result[0][0].as<int>();
                    std::cout << "✓ Пациентов в БД: " << patient_count << std::endl;
                    txn.commit();
                }
                
                // Проверяем таблицу patient_visits
                {
                    pqxx::work txn(*conn);
                    try {
                        auto result = txn.exec("SELECT COUNT(*) FROM patient_visits");
                        int visits_count = result[0][0].as<int>();
                        std::cout << "✓ Приемов в БД: " << visits_count << std::endl;
                        txn.commit();
                    } catch (const std::exception& e) {
                        txn.abort();
                        std::cout << "⚠ Таблица приемов не найдена. Запустите скрипт init_fixed.sql для создания таблиц" << std::endl;
                    }
                }
                
            } catch (const std::exception& e) {
                std::cout << "⚠ Не удалось проверить структуру БД: " << e.what() << std::endl;
            }
            
        } catch (const std::exception& e) {
            std::cout << "⚠ База данных не доступна: " << e.what() << std::endl;
            std::cout << "⚠ Сервер запустится в демо-режиме" << std::endl;
        }
        
        // Запускаем сервер
        HttpServer server(8080);
        server.start();
        
        std::cout << "\n" << std::string(50, '=') << std::endl;
        std::cout << "✓ Сервер запущен: http://localhost:8080" << std::endl;
        std::cout << "✓ Тестовый пользователь: doctor / doctor123" << std::endl;
        std::cout << "\nДоступные разделы:" << std::endl;
        std::cout << "• /              - Главная страница" << std::endl;
        std::cout << "• /login.html    - Вход в систему" << std::endl;
        std::cout << "• /dashboard.html - Панель управления" << std::endl;
        std::cout << "• /patients_list.html - Список пациентов" << std::endl;
        std::cout << "• /patient_form.html - Добавить пациента" << std::endl;
        std::cout << "\nНовый функционал в разделе 'Приемы':" << std::endl;
        std::cout << "• 📅 Управление приемами пациентов" << std::endl;
        std::cout << "• 🟢 Живые статусы приемов" << std::endl;
        std::cout << "• 🔍 Поиск пациентов для приема" << std::endl;
        std::cout << "• 📋 История приемов" << std::endl;
        std::cout << std::string(50, '=') << std::endl;
        std::cout << "Нажмите Ctrl+C для остановки" << std::endl;
        
        // Главный цикл
        while (running) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
        
        server.stop();
        std::cout << "\nСервер остановлен." << std::endl;
        
    } catch (const std::exception& e) {
        std::cerr << "\n=== КРИТИЧЕСКАЯ ОШИБКА ===" << std::endl;
        std::cerr << "ОШИБКА: " << e.what() << std::endl;
        std::cerr << "==========================" << std::endl;
        return 1;
    }
    
    return 0;
}

