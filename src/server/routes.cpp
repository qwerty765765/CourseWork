#include "routes.h"
#include "../auth/auth.h"
#include "../database/database.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <map>
#include <vector>
#include <algorithm>
#include <pqxx/pqxx>
#include <filesystem>
#include <chrono>
#include <iomanip>

namespace fs = std::filesystem;

// Функция извлечения session_id из куки
std::string extract_session_id(const std::string& cookie) {
    if (cookie.empty()) return "";
    
    size_t pos = cookie.find("session_id=");
    if (pos == std::string::npos) return "";
    
    pos += 11; // Длина "session_id="
    size_t end = cookie.find(";", pos);
    if (end == std::string::npos) {
        return cookie.substr(pos);
    }
    return cookie.substr(pos, end - pos);
}

// Функция для парсинга multipart/form-data
std::map<std::string, std::string> parseMultipartFormData(const std::string& request, const std::string& boundary) {
    std::map<std::string, std::string> result;
    
    if (boundary.empty()) {
        return result;
    }
    
    std::string boundary_str = "--" + boundary;
    size_t boundary_len = boundary_str.length();
    
    size_t pos = 0;
    while (pos < request.length()) {
        // Ищем начало boundary
        size_t boundary_start = request.find(boundary_str, pos);
        if (boundary_start == std::string::npos) {
            break;
        }
        
        // Находим конец заголовков (два перевода строки)
        size_t headers_end = request.find("\r\n\r\n", boundary_start);
        if (headers_end == std::string::npos) {
            break;
        }
        
        // Извлекаем заголовки
        size_t headers_start = boundary_start + boundary_len;
        std::string headers = request.substr(headers_start + 2, headers_end - headers_start - 2);
        
        // Ищем имя поля в заголовках
        size_t name_pos = headers.find("name=\"");
        if (name_pos != std::string::npos) {
            size_t name_start = name_pos + 6;
            size_t name_end = headers.find("\"", name_start);
            if (name_end != std::string::npos) {
                std::string name = headers.substr(name_start, name_end - name_start);
                
                // Находим конец данных
                size_t data_start = headers_end + 4;
                size_t data_end = request.find(boundary_str, data_start);
                if (data_end == std::string::npos) {
                    // Последняя часть
                    data_end = request.find(boundary_str + "--", data_start);
                    if (data_end == std::string::npos) {
                        data_end = request.length() - 2; // Вычитаем \r\n в конце
                    }
                } else {
                    data_end -= 2; // Вычитаем \r\n перед следующим boundary
                }
                
                // Извлекаем данные
                if (data_end > data_start) {
                    std::string data = request.substr(data_start, data_end - data_start);
                    result[name] = data;
                }
                
                // Ищем имя файла
                size_t filename_pos = headers.find("filename=\"");
                if (filename_pos != std::string::npos) {
                    size_t filename_start = filename_pos + 10;
                    size_t filename_end = headers.find("\"", filename_start);
                    if (filename_end != std::string::npos) {
                        std::string filename = headers.substr(filename_start, filename_end - filename_start);
                        result["_filename"] = filename;
                    }
                }
                
                pos = data_end;
            }
        } else {
            pos = boundary_start + boundary_len;
        }
    }
    
    return result;
}

// Функция проверки авторизации
bool check_auth(const std::string& cookie) {
    std::string session_id = extract_session_id(cookie);
    return Auth::validate_session(session_id);
}

// Функция для отправки JSON ответа
std::string json_response(bool success, const std::string& message = "", 
                         const std::string& redirect = "", 
                         const std::string& data = "") {
    std::string response = "HTTP/1.1 200 OK\r\n";
    response += "Content-Type: application/json\r\n";
    response += "Access-Control-Allow-Origin: *\r\n";
    
    std::string json = "{";
    json += "\"success\":" + std::string(success ? "true" : "false");
    
    if (!message.empty()) {
        std::string safe_msg;
        for (char c : message) {
            if (c == '"') safe_msg += "\\\"";
            else if (c == '\\') safe_msg += "\\\\";
            else if (c == '\n') safe_msg += "\\n";
            else if (c == '\r') safe_msg += "\\r";
            else if (c == '\t') safe_msg += "\\t";
            else safe_msg += c;
        }
        json += ",\"message\":\"" + safe_msg + "\"";
    }
    
    if (!redirect.empty()) {
        json += ",\"redirect\":\"" + redirect + "\"";
    }
    
    if (!data.empty()) {
        // data уже должна быть в формате JSON
        json += ",\"data\":" + data;
    }
    
    json += "}";
    
    response += "Content-Length: " + std::to_string(json.length()) + "\r\n\r\n";
    response += json;
    
    return response;
}

// Функция для отправки HTML ответа
std::string html_response(const std::string& content, int status = 200) {
    std::string status_text = "OK";
    if (status == 401) status_text = "Unauthorized";
    else if (status == 404) status_text = "Not Found";
    else if (status == 500) status_text = "Internal Server Error";
    
    std::string response = "HTTP/1.1 " + std::to_string(status) + " " + status_text + "\r\n";
    response += "Content-Type: text/html; charset=utf-8\r\n";
    response += "Content-Length: " + std::to_string(content.length()) + "\r\n";
    response += "\r\n";
    response += content;
    
    return response;
}

// Функция для отправки простого текстового ответа
std::string text_response(const std::string& text, const std::string& content_type = "text/plain") {
    std::string response = "HTTP/1.1 200 OK\r\n";
    response += "Content-Type: " + content_type + "\r\n";
    response += "Content-Length: " + std::to_string(text.length()) + "\r\n";
    response += "\r\n";
    response += text;
    
    return response;
}

// Вспомогательная функция для экранирования JSON
std::string escape_json(const std::string& s) {
    std::ostringstream o;
    for (auto c = s.cbegin(); c != s.cend(); c++) {
        switch (*c) {
            case '"': o << "\\\""; break;
            case '\\': o << "\\\\"; break;
            case '\b': o << "\\b"; break;
            case '\f': o << "\\f"; break;
            case '\n': o << "\\n"; break;
            case '\r': o << "\\r"; break;
            case '\t': o << "\\t"; break;
            default:
                if ('\x00' <= *c && *c <= '\x1f') {
                    o << "\\u" << std::hex << std::setw(4) << std::setfill('0') << (int)*c;
                } else {
                    o << *c;
                }
        }
    }
    return o.str();
}
// Функция для получения текущей даты
std::string getCurrentDate() {
    auto now = std::chrono::system_clock::now();
    auto in_time_t = std::chrono::system_clock::to_time_t(now);

    std::stringstream ss;
    ss << std::put_time(std::localtime(&in_time_t), "%d.%m.%Y %H:%M");
    return ss.str();
}

// Функция для генерации HTML отчета
std::string generateMonthlyReportHTML(const std::string& month_str) {
    // Простой HTML шаблон отчета
    std::string html = R"(
        <!DOCTYPE html>
        <html lang="ru">
        <head>
            <meta charset="UTF-8">
            <title>Медицинский отчет за )" + month_str + R"(</title>
            <style>
                body {
                    font-family: Arial, sans-serif;
                    margin: 20px;
                    line-height: 1.6;
                    color: #333;
                }
                .header {
                    text-align: center;
                    margin-bottom: 30px;
                    border-bottom: 2px solid #007bff;
                    padding-bottom: 15px;
                }
                .stats {
                    display: grid;
                    grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
                    gap: 15px;
                    margin-bottom: 25px;
                }
                .stat-box {
                    text-align: center;
                    padding: 15px;
                    border: 1px solid #ddd;
                    border-radius: 5px;
                    background: #f8f9fa;
                }
                .stat-number {
                    font-size: 28px;
                    font-weight: bold;
                    color: #007bff;
                    margin-bottom: 5px;
                }
                table {
                    width: 100%;
                    border-collapse: collapse;
                    margin-bottom: 25px;
                }
                th, td {
                    border: 1px solid #ddd;
                    padding: 10px;
                    text-align: left;
                }
                th {
                    background-color: #007bff;
                    color: white;
                }
                .footer {
                    margin-top: 40px;
                    padding-top: 20px;
                    border-top: 1px solid #ddd;
                    text-align: center;
                    font-size: 12px;
                    color: #666;
                }
            </style>
        </head>
        <body>
            <div class="header">
                <h1>🏥 Медицинский отчет</h1>
                <h2>)" + month_str + R"(</h2>
                <p>Дата формирования: )" + getCurrentDate() + R"(</p>
            </div>
            
            <div class="stats">
                <div class="stat-box">
                    <div class="stat-number">--</div>
                    <div>Пациентов принято</div>
                </div>
                <div class="stat-box">
                    <div class="stat-number">--</div>
                    <div>Завершенных приемов</div>
                </div>
                <div class="stat-box">
                    <div class="stat-number">--</div>
                    <div>Рабочих дней</div>
                </div>
                <div class="stat-box">
                    <div class="stat-number">--</div>
                    <div>Среднее приемов в день</div>
                </div>
            </div>
            
            <div class="footer">
                <p>© Медицинская система. Отчет сформирован автоматически.</p>
                <p>Для получения полного отчета с данными используйте веб-интерфейс.</p>
            </div>
        </body>
        </html>
    )";

    return html;
}



std::string handle_http_request(const std::string& request) {
    std::cout << "\n=== НОВЫЙ ЗАПРОС ===" << std::endl;
    
    std::istringstream stream(request);
    std::string method, path, protocol;
    stream >> method >> path >> protocol;
    
    std::cout << "Метод: " << method << ", Путь: " << path << std::endl;
    
    // Читаем ВСЕ заголовки до пустой строки
    std::map<std::string, std::string> headers;
    std::string line;
    
    // Пропускаем остаток первой строки
    std::getline(stream, line);
    
    // Читаем заголовки
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        
        if (line.empty()) {
            break;
        }
        
        size_t colon_pos = line.find(':');
        if (colon_pos != std::string::npos) {
            std::string key = line.substr(0, colon_pos);
            std::string value = line.substr(colon_pos + 1);
            
            size_t first_non_space = value.find_first_not_of(' ');
            if (first_non_space != std::string::npos) {
                value = value.substr(first_non_space);
            }
            
            headers[key] = value;
        }
    }
    
    // Читаем body
    std::string body;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        body += line;
    }
    
    // ============ НОВЫЕ API ДЛЯ РАЗДЕЛА ПАЦИЕНТОВ ============
    
    // 1. API для статистики
    if (method == "GET" && path == "/api/stats") {
        std::cout << "=== ПОЛУЧЕНИЕ СТАТИСТИКИ ===" << std::endl;

        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация");
        }

        try {
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return text_response("{\"patients\":0,\"visits_today\":0}", "application/json");
            }

            pqxx::work txn(*conn);

            // Количество пациентов
            auto patient_result = txn.exec("SELECT COUNT(*) FROM patients");
            int patient_count = patient_result[0][0].as<int>();

            // Количество приемов сегодня
            auto today_result = txn.exec("SELECT COUNT(*) FROM patient_visits WHERE DATE(start_time) = CURRENT_DATE");
            int visits_today = today_result[0][0].as<int>();

            std::string json = "{";
            json += "\"patients\":" + std::to_string(patient_count);
            json += ",\"visits_today\":" + std::to_string(visits_today);
            json += "}";

            return text_response(json, "application/json");

        }
        catch (const std::exception& e) {
            std::cerr << "ОШИБКА при получении статистики: " << e.what() << std::endl;
            return text_response("{\"patients\":0,\"visits_today\":0}", "application/json");
        }
    }
    
    // 2. API для обновления истории болезни
    if (method == "POST" && path == "/api/update_medical_history") {
        std::cout << "=== ОБНОВЛЕНИЕ МЕДИЦИНСКОЙ ИСТОРИИ ===" << std::endl;
        
        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация", "/login.html");
        }
        
        if (body.empty()) {
            return json_response(false, "Данные не получены");
        }
        
        std::map<std::string, std::string> params;
        
        size_t pos = 0;
        while (pos < body.length()) {
            size_t eq_pos = body.find('=', pos);
            if (eq_pos == std::string::npos) break;
            
            std::string key = body.substr(pos, eq_pos - pos);
            
            size_t amp_pos = body.find('&', eq_pos + 1);
            if (amp_pos == std::string::npos) {
                amp_pos = body.length();
            }
            
            std::string value = body.substr(eq_pos + 1, amp_pos - eq_pos - 1);
            
            std::string decoded_value;
            for (size_t i = 0; i < value.length(); ++i) {
                if (value[i] == '%' && i + 2 < value.length()) {
                    std::string hex = value.substr(i + 1, 2);
                    unsigned int byte;
                    try {
                        byte = std::stoi(hex, nullptr, 16);
                    } catch (...) {
                        byte = '?';
                    }
                    decoded_value += static_cast<char>(byte);
                    i += 2;
                } else if (value[i] == '+') {
                    decoded_value += ' ';
                } else {
                    decoded_value += value[i];
                }
            }
            
            params[key] = decoded_value;
            pos = amp_pos + 1;
        }
        
        std::string patient_id_str = params["patient_id"];
        std::string medical_history = params["medical_history"];
        
        if (patient_id_str.empty()) {
            return json_response(false, "ID пациента не указан");
        }
        
        try {
            int patient_id = std::stoi(patient_id_str);
            
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return json_response(false, "Ошибка подключения к базе данных");
            }
            
            pqxx::work txn(*conn);
            
            txn.exec_params(
                "UPDATE patients SET medical_history = $1 WHERE id = $2",
                medical_history,
                patient_id
            );
            
            txn.commit();
            std::cout << "✓ Медицинская история для пациента ID " << patient_id << " обновлена" << std::endl;
            
            return json_response(true, "Медицинская история сохранена");
            
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при сохранении медицинской истории: " << e.what() << std::endl;
            return json_response(false, "Ошибка базы данных: " + std::string(e.what()));
        }
    }
    
    // 3. API для получения снимков пациента
    if (method == "GET" && path.find("/api/patient_images/") == 0) {
        std::cout << "=== ПОЛУЧЕНИЕ СНИМКОВ ПАЦИЕНТА ===" << std::endl;
        
        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация");
        }
        
        std::string id_str = path.substr(20); // "/api/patient_images/".length() = 20
        if (id_str.empty()) {
            return text_response("[]", "application/json");
        }
        
        try {
            int patient_id = std::stoi(id_str);
            
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return text_response("[]", "application/json");
            }
            
            pqxx::work txn(*conn);
            auto result = txn.exec_params(
                "SELECT id, filename, file_type, description, file_size, upload_date "
                "FROM patient_images WHERE patient_id = $1 ORDER BY upload_date DESC",
                patient_id
            );
            
            std::string json = "[";
            bool first = true;
            
            for (const auto& row : result) {
                if (!first) json += ",";
                first = false;
                
                json += "{";
                json += "\"id\":" + std::to_string(row["id"].as<int>());
                json += ",\"filename\":\"" + row["filename"].as<std::string>("") + "\"";
                json += ",\"file_type\":\"" + row["file_type"].as<std::string>("") + "\"";
                json += ",\"description\":\"" + row["description"].as<std::string>("") + "\"";
                json += ",\"file_size\":" + std::to_string(row["file_size"].as<int>(0));
                json += ",\"upload_date\":\"" + row["upload_date"].as<std::string>("") + "\"";
                json += "}";
            }
            
            json += "]";
            
            return text_response(json, "application/json");
            
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при получении снимков: " << e.what() << std::endl;
            return text_response("[]", "application/json");
        }
    }
    
    // 4. API для загрузки снимка (упрощенная версия)
    if (method == "POST" && path == "/api/upload_image") {
        std::cout << "=== ЗАГРУЗКА СНИМКА ===" << std::endl;
        
        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация", "/login.html");
        }
        
        // Упрощенная реализация - в продакшене нужно парсить multipart/form-data
        try {
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return json_response(false, "Ошибка подключения к базе данных");
            }
            
            // Извлекаем данные из body (упрощенно)
            std::string patient_id = "1"; // Для демо
            std::string filename = "demo_image.jpg";
            std::string description = "Демонстрационный снимок";
            
            pqxx::work txn(*conn);
            
            txn.exec_params(
                "INSERT INTO patient_images (patient_id, filename, file_type, description, file_size) "
                "VALUES ($1, $2, $3, $4, $5)",
                patient_id,
                filename,
                "image/jpeg",
                description,
                1024
            );
            
            txn.commit();
            std::cout << "✓ Демо-снимок добавлен в БД" << std::endl;
            
            return json_response(true, "Демо-снимок добавлен (реальная загрузка требует доработки)");
            
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при загрузке снимка: " << e.what() << std::endl;
            return json_response(false, "Ошибка: " + std::string(e.what()));
        }
    }
    
    // 5. API для удаления снимка
    if (method == "DELETE" && path.find("/api/delete_image/") == 0) {
        std::cout << "=== УДАЛЕНИЕ СНИМКА ===" << std::endl;
    
    // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация", "/login.html");
        }
    
        std::string id_str = path.substr(18); // "/api/delete_image/".length() = 18
        if (id_str.empty()) {
            return json_response(false, "ID снимка не указан");
        }
    
        try {
            int image_id = std::stoi(id_str);
        
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return json_response(false, "Ошибка подключения к базе данных");
            }
        
        // Сначала получаем информацию о файле для удаления с диска
            std::string file_path;
            std::string filename;
        
            {
                pqxx::work txn(*conn);
                auto result = txn.exec_params(
                    "SELECT filename, file_path FROM patient_images WHERE id = $1",
                    image_id
                );
            
                if (result.empty()) {
                    return json_response(false, "Снимок не найден");
                }
            
                filename = result[0]["filename"].as<std::string>();
                file_path = result[0]["file_path"].as<std::string>("");
            
                txn.abort(); // Закрываем транзакцию без коммита
            }
        
        // Удаляем запись из БД
            {
                pqxx::work txn(*conn);
                txn.exec_params(
                    "DELETE FROM patient_images WHERE id = $1",
                    image_id
                );
                txn.commit();
            }
        
        // Удаляем физический файл с диска
            if (!file_path.empty() && fs::exists(file_path)) {
                try {
                    fs::remove(file_path);
                    std::cout << "✓ Файл удален с диска: " << file_path << std::endl;
                } catch (const std::exception& file_error) {
                    std::cerr << "⚠ Ошибка при удалении файла с диска: " << file_error.what() << std::endl;
                // Продолжаем, так как запись из БД уже удалена
                }
            } else if (!filename.empty()) {
            // Пробуем найти файл в папке uploads
                std::string upload_path = "uploads/" + filename;
                if (fs::exists(upload_path)) {
                    try {
                        fs::remove(upload_path);
                        std::cout << "✓ Файл удален из uploads: " << upload_path << std::endl;
                    } catch (const std::exception& file_error) {
                        std::cerr << "⚠ Ошибка при удалении файла из uploads: " << file_error.what() << std::endl;
                    }
                }
            }
        
            std::cout << "✓ Снимок ID " << image_id << " удален из БД" << std::endl;
        
            return json_response(true, "Снимок удален");
        
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при удалении снимка: " << e.what() << std::endl;
            return json_response(false, "Ошибка базы данных: " + std::string(e.what()));
        }
    }
    
    // 6. API для получения анализов пациента
    if (method == "GET" && path.find("/api/patient_analyses/") == 0) {
        std::cout << "=== ПОЛУЧЕНИЕ АНАЛИЗОВ ПАЦИЕНТА ===" << std::endl;
        
        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация");
        }
        
        std::string id_str = path.substr(22); // "/api/patient_analyses/".length() = 22
        if (id_str.empty()) {
            return text_response("[]", "application/json");
        }
        
        try {
            int patient_id = std::stoi(id_str);
            
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return text_response("[]", "application/json");
            }
            
            pqxx::work txn(*conn);
            auto result = txn.exec_params(
                "SELECT id, analysis_type, analysis_date, results, doctor_notes, created_at "
                "FROM patient_analyses WHERE patient_id = $1 ORDER BY analysis_date DESC",
                patient_id
            );
            
            std::string json = "[";
            bool first = true;
            
            for (const auto& row : result) {
                if (!first) json += ",";
                first = false;
                
                json += "{";
                json += "\"id\":" + std::to_string(row["id"].as<int>());
                json += ",\"analysis_type\":\"" + row["analysis_type"].as<std::string>("") + "\"";
                json += ",\"analysis_date\":\"" + row["analysis_date"].as<std::string>("") + "\"";
                json += ",\"results\":\"" + escape_json(row["results"].as<std::string>("")) + "\"";
                json += ",\"doctor_notes\":\"" + escape_json(row["doctor_notes"].as<std::string>("")) + "\"";
                json += ",\"created_at\":\"" + row["created_at"].as<std::string>("") + "\"";
                json += "}";
            }
            
            json += "]";
            
            return text_response(json, "application/json");
            
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при получении анализов: " << e.what() << std::endl;
            return text_response("[]", "application/json");
        }
    }
    
    // 7. API для добавления анализа
    if (method == "POST" && path == "/api/add_analysis") {
        std::cout << "=== ДОБАВЛЕНИЕ АНАЛИЗА ===" << std::endl;
        
        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация", "/login.html");
        }
        
        if (body.empty()) {
            return json_response(false, "Данные не получены");
        }
        
        std::map<std::string, std::string> params;
        
        size_t pos = 0;
        while (pos < body.length()) {
            size_t eq_pos = body.find('=', pos);
            if (eq_pos == std::string::npos) break;
            
            std::string key = body.substr(pos, eq_pos - pos);
            
            size_t amp_pos = body.find('&', eq_pos + 1);
            if (amp_pos == std::string::npos) {
                amp_pos = body.length();
            }
            
            std::string value = body.substr(eq_pos + 1, amp_pos - eq_pos - 1);
            
            std::string decoded_value;
            for (size_t i = 0; i < value.length(); ++i) {
                if (value[i] == '%' && i + 2 < value.length()) {
                    std::string hex = value.substr(i + 1, 2);
                    unsigned int byte;
                    try {
                        byte = std::stoi(hex, nullptr, 16);
                    } catch (...) {
                        byte = '?';
                    }
                    decoded_value += static_cast<char>(byte);
                    i += 2;
                } else if (value[i] == '+') {
                    decoded_value += ' ';
                } else {
                    decoded_value += value[i];
                }
            }
            
            params[key] = decoded_value;
            pos = amp_pos + 1;
        }
        
        std::string patient_id_str = params["patient_id"];
        std::string analysis_type = params["analysis_type"];
        std::string analysis_date = params["analysis_date"];
        std::string results = params["results"];
        std::string doctor_notes = params["doctor_notes"];
        
        if (patient_id_str.empty() || analysis_type.empty() || analysis_date.empty() || results.empty()) {
            return json_response(false, "Заполните все обязательные поля");
        }
        
        try {
            int patient_id = std::stoi(patient_id_str);
            
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return json_response(false, "Ошибка подключения к базе данных");
            }
            
            pqxx::work txn(*conn);
            
            txn.exec_params(
                "INSERT INTO patient_analyses (patient_id, analysis_type, analysis_date, results, doctor_notes) "
                "VALUES ($1, $2, $3, $4, $5)",
                patient_id,
                analysis_type,
                analysis_date,
                results,
                doctor_notes
            );
            
            txn.commit();
            std::cout << "✓ Анализ для пациента ID " << patient_id << " добавлен" << std::endl;
            
            return json_response(true, "Анализ успешно добавлен");
            
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при добавлении анализа: " << e.what() << std::endl;
            return json_response(false, "Ошибка базы данных: " + std::string(e.what()));
        }
    }
    
    // 8. API для удаления анализа
    if (method == "DELETE" && path.find("/api/delete_analysis/") == 0) {
        std::cout << "=== УДАЛЕНИЕ АНАЛИЗА ===" << std::endl;
        
        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация", "/login.html");
        }
        
        std::string id_str = path.substr(21); // "/api/delete_analysis/".length() = 21
        if (id_str.empty()) {
            return json_response(false, "ID анализа не указан");
        }
        
        try {
            int analysis_id = std::stoi(id_str);
            
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return json_response(false, "Ошибка подключения к базе данных");
            }
            
            pqxx::work txn(*conn);
            
            txn.exec_params(
                "DELETE FROM patient_analyses WHERE id = $1",
                analysis_id
            );
            
            txn.commit();
            std::cout << "✓ Анализ ID " << analysis_id << " удален" << std::endl;
            
            return json_response(true, "Анализ удален");
            
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при удалении анализа: " << e.what() << std::endl;
            return json_response(false, "Ошибка базы данных: " + std::string(e.what()));
        }
    }
    
    // 9. API для загрузки файла (ИСПРАВЛЕННАЯ ВЕРСИЯ)
    if (method == "POST" && path == "/api/upload_file") {
        std::cout << "=== ЗАГРУЗКА ФАЙЛА ===" << std::endl;

        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация", "/login.html");
        }

        try {
            // Получаем Content-Type
            std::string content_type = headers.count("Content-Type") ? headers.at("Content-Type") : "";
            std::string boundary;
        
            // Извлекаем boundary из Content-Type
            size_t boundary_pos = content_type.find("boundary=");
            if (boundary_pos != std::string::npos) {
                boundary = content_type.substr(boundary_pos + 9);
                // Удаляем возможные кавычки
                if (!boundary.empty() && boundary[0] == '"') {
                    boundary = boundary.substr(1, boundary.length() - 2);
                }
            }
        
            std::string filename;
            std::string file_content;
            std::string patient_id;
            std::string description;
        
            if (!boundary.empty()) {
                // Парсим multipart данные
                std::map<std::string, std::string> form_data = parseMultipartFormData(request, boundary);
            
                // Извлекаем данные
                if (form_data.count("file")) {
                     file_content = form_data["file"];
                 }
                 if (form_data.count("_filename")) {
                    filename = form_data["_filename"];
                }
                if (form_data.count("patient_id")) {
                    patient_id = form_data["patient_id"];
                }
                if (form_data.count("description")) {
                    description = form_data["description"];
                }
            } else {
            // Альтернативный способ извлечения данных
                std::cout << "⚠ Boundary не найден, пытаемся извлечь данные альтернативным способом..." << std::endl;
            
            // Пытаемся найти patient_id в теле запроса
                size_t patient_id_pos = body.find("patient_id");
                if (patient_id_pos != std::string::npos) {
                    size_t value_start = body.find('=', patient_id_pos) + 1;
                    if (value_start != std::string::npos) {
                        size_t value_end = body.find('\r', value_start);
                        if (value_end == std::string::npos) {
                            value_end = body.find('\n', value_start);
                        }
                        if (value_end != std::string::npos) {
                            patient_id = body.substr(value_start, value_end - value_start);
                        }
                    }
                }
            }
        
        // Если patient_id не найден, используем значение по умолчанию
            if (patient_id.empty()) {
                patient_id = "1";
            }
            if (description.empty()) {
                description = "Загруженный файл";
            }
        
        // Создаем уникальное имя файла
            auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
        
            if (filename.empty()) {
                 filename = "file_" + std::to_string(timestamp) + ".dat";
            }
        
        // Убираем небезопасные символы из имени файла
            std::string safe_filename;
            for (char c : filename) {
                if (isalnum(c) || c == '.' || c == '-' || c == '_') {
                    safe_filename += c;
                } else {
                    safe_filename += '_';
                }
            }
        
        // Добавляем timestamp к имени файла для уникальности
            size_t dot_pos = safe_filename.find_last_of('.');
            if (dot_pos != std::string::npos) {
                std::string name = safe_filename.substr(0, dot_pos);
                std::string ext = safe_filename.substr(dot_pos);
                safe_filename = name + "_" + std::to_string(timestamp) + ext;
            } else {
                safe_filename = safe_filename + "_" + std::to_string(timestamp);
            }
        
            std::string filepath = "uploads/" + safe_filename;
        
        // Создаем папку если нет
            if (!fs::exists("uploads")) {
                fs::create_directories("uploads");
            }
        
        // Сохраняем файл
            std::ofstream file(filepath, std::ios::binary);
            if (!file) {
                return json_response(false, "Не удалось создать файл на сервере");
            }
        
            file.write(file_content.c_str(), file_content.size());
            file.close();
        
            std::cout << "✓ Файл сохранен: " << filepath << " (" << file_content.size() << " байт)" << std::endl;
            std::cout << "✓ patient_id: " << patient_id << std::endl;
        
        // Определяем тип файла по расширению
            std::string file_type = "application/octet-stream";
            std::string lower_filename = safe_filename;
            std::transform(lower_filename.begin(), lower_filename.end(), lower_filename.begin(), ::tolower);
        
            if (lower_filename.find(".jpg") != std::string::npos || 
                lower_filename.find(".jpeg") != std::string::npos) {
                file_type = "image/jpeg";
            } else if (lower_filename.find(".png") != std::string::npos) {
                file_type = "image/png";
            } else if (lower_filename.find(".gif") != std::string::npos) {
                file_type = "image/gif";
            } else if (lower_filename.find(".pdf") != std::string::npos) {
                file_type = "application/pdf";
            }
        
        // Сохраняем информацию в БД
            try {
                auto* conn = Database::getInstance().get_connection();
                if (conn && conn->is_open()) {
                    pqxx::work txn(*conn);
                
                // Проверяем, что patient_id является числом
                    int patient_id_int;
                    try {
                        patient_id_int = std::stoi(patient_id);
                    } catch (...) {
                        patient_id_int = 1; // Значение по умолчанию при ошибке
                    }
                
                    txn.exec_params(
                        "INSERT INTO patient_images (patient_id, filename, file_type, description, file_size, file_path) "
                        "VALUES ($1, $2, $3, $4, $5, $6)",
                        patient_id_int,
                        safe_filename,
                        file_type,
                        description,
                        (int)file_content.size(),
                        filepath
                    );
                
                    txn.commit();
                    std::cout << "✓ Запись добавлена в БД для пациента " << patient_id_int << std::endl; // ИСПРАВЛЕНО: убраны скобки
                
                } else {
                    std::cout << "⚠ БД недоступна, файл сохранен но не записан в БД" << std::endl;
                }
            } catch (const std::exception& db_error) {
                std::cerr << "⚠ ОШИБКА БД: " << db_error.what() << std::endl;
            // Файл все равно сохранен
            }
        
            return json_response(true, "Файл успешно загружен: " + safe_filename);
        
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при загрузке файла: " << e.what() << std::endl;
            return json_response(false, "Ошибка сервера: " + std::string(e.what()));
        }
    }
    
    // 10. API для получения файла
    if (method == "GET" && path.find("/uploads/") == 0) {
        std::string filename = path.substr(8); // "/uploads/".length() = 8
    
        std::string filepath = "uploads/" + filename;
    
        if (!fs::exists(filepath)) {
            return html_response("<h1>404 - Файл не найден</h1>", 404);
        }
    
        std::ifstream file(filepath, std::ios::binary);
        if (!file) {
            return html_response("<h1>500 - Ошибка чтения файла</h1>", 500);
        }
    
        std::string content((std::istreambuf_iterator<char>(file)), 
                           std::istreambuf_iterator<char>());
    
        // Определяем тип контента по расширению файла
        std::string content_type = "application/octet-stream";
        if (filename.find(".jpg") != std::string::npos || filename.find(".jpeg") != std::string::npos) {
            content_type = "image/jpeg";
        } else if (filename.find(".png") != std::string::npos) {
            content_type = "image/png";
        } else if (filename.find(".gif") != std::string::npos) {
            content_type = "image/gif";
        } else if (filename.find(".pdf") != std::string::npos) {
            content_type = "application/pdf";
        }
    
        std::string response = "HTTP/1.1 200 OK\r\n";
        response += "Content-Type: " + content_type + "\r\n";
        response += "Content-Length: " + std::to_string(content.length()) + "\r\n\r\n";
        response += content;
    
        return response;
    }

    // 11. API для получения списка приемов
    if (method == "GET" && path == "/api/visits") {
        std::cout << "=== ПОЛУЧЕНИЕ СПИСКА ПРИЕМОВ ===" << std::endl;

        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация");
        }

        try {
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return text_response("[]", "application/json");
            }

            pqxx::work txn(*conn);
            auto result = txn.exec(
                "SELECT id, patient_id, start_time, end_time, doctor_notes, status "
                "FROM patient_visits "
                "ORDER BY start_time DESC"
            );

            std::string json = "[";
            bool first = true;

            for (const auto& row : result) {
                if (!first) json += ",";
                first = false;

                json += "{";
                json += "\"id\":" + std::to_string(row["id"].as<int>());
                json += ",\"patient_id\":" + std::to_string(row["patient_id"].as<int>());
                json += ",\"start_time\":\"" + row["start_time"].as<std::string>("") + "\"";
                json += ",\"end_time\":\"" + (row["end_time"].is_null() ? "" : row["end_time"].as<std::string>()) + "\"";
                json += ",\"doctor_notes\":\"" + escape_json(row["doctor_notes"].as<std::string>("")) + "\"";
                json += ",\"status\":\"" + row["status"].as<std::string>("") + "\"";
                json += "}";
            }

            json += "]";

            return text_response(json, "application/json");

        }
        catch (const std::exception& e) {
            std::cerr << "ОШИБКА при получении приемов: " << e.what() << std::endl;
            return text_response("[]", "application/json");
        }
    }

    // 12. API для начала приема
    if (method == "POST" && path == "/api/visits/start") {
        std::cout << "=== НАЧАЛО ПРИЕМА ===" << std::endl;

        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация", "/login.html");
        }

        if (body.empty()) {
            return json_response(false, "Данные не получены");
        }

        std::map<std::string, std::string> params;

        size_t pos = 0;
        while (pos < body.length()) {
            size_t eq_pos = body.find('=', pos);
            if (eq_pos == std::string::npos) break;

            std::string key = body.substr(pos, eq_pos - pos);

            size_t amp_pos = body.find('&', eq_pos + 1);
            if (amp_pos == std::string::npos) {
                amp_pos = body.length();
            }

            std::string value = body.substr(eq_pos + 1, amp_pos - eq_pos - 1);

            std::string decoded_value;
            for (size_t i = 0; i < value.length(); ++i) {
                if (value[i] == '%' && i + 2 < value.length()) {
                    std::string hex = value.substr(i + 1, 2);
                    unsigned int byte;
                    try {
                        byte = std::stoi(hex, nullptr, 16);
                    }
                    catch (...) {
                        byte = '?';
                    }
                    decoded_value += static_cast<char>(byte);
                    i += 2;
                }
                else if (value[i] == '+') {
                    decoded_value += ' ';
                }
                else {
                    decoded_value += value[i];
                }
            }

            params[key] = decoded_value;
            pos = amp_pos + 1;
        }

        std::string patient_id_str = params["patient_id"];

        if (patient_id_str.empty()) {
            return json_response(false, "ID пациента не указан");
        }

        try {
            int patient_id = std::stoi(patient_id_str);

            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return json_response(false, "Ошибка подключения к базе данных");
            }

            // Проверяем, есть ли активный прием
            pqxx::work txn(*conn);
            auto active_result = txn.exec(
                "SELECT id FROM patient_visits WHERE status = 'in_progress'"
            );

            if (!active_result.empty()) {
                txn.abort();
                return json_response(false, "Завершите начатый прием перед началом нового");
            }

            // Создаем новый прием
            txn.exec_params(
                "INSERT INTO patient_visits (patient_id, status) "
                "VALUES ($1, 'in_progress')",
                patient_id
            );

            txn.commit();
            std::cout << "✓ Прием для пациента ID " << patient_id << " начат" << std::endl;

            return json_response(true, "Прием начат");

        }
        catch (const std::exception& e) {
            std::cerr << "ОШИБКА при начале приема: " << e.what() << std::endl;
            return json_response(false, "Ошибка базы данных: " + std::string(e.what()));
        }
    }

    // 13. API для завершения приема
    if (method == "POST" && path == "/api/visits/end") {
        std::cout << "=== ЗАВЕРШЕНИЕ ПРИЕМА ===" << std::endl;

        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация", "/login.html");
        }

        if (body.empty()) {
            return json_response(false, "Данные не получены");
        }

        std::map<std::string, std::string> params;

        size_t pos = 0;
        while (pos < body.length()) {
            size_t eq_pos = body.find('=', pos);
            if (eq_pos == std::string::npos) break;

            std::string key = body.substr(pos, eq_pos - pos);

            size_t amp_pos = body.find('&', eq_pos + 1);
            if (amp_pos == std::string::npos) {
                amp_pos = body.length();
            }

            std::string value = body.substr(eq_pos + 1, amp_pos - eq_pos - 1);

            std::string decoded_value;
            for (size_t i = 0; i < value.length(); ++i) {
                if (value[i] == '%' && i + 2 < value.length()) {
                    std::string hex = value.substr(i + 1, 2);
                    unsigned int byte;
                    try {
                        byte = std::stoi(hex, nullptr, 16);
                    }
                    catch (...) {
                        byte = '?';
                    }
                    decoded_value += static_cast<char>(byte);
                    i += 2;
                }
                else if (value[i] == '+') {
                    decoded_value += ' ';
                }
                else {
                    decoded_value += value[i];
                }
            }

            params[key] = decoded_value;
            pos = amp_pos + 1;
        }

        std::string patient_id_str = params["patient_id"];
        std::string doctor_notes = params["doctor_notes"];

        if (patient_id_str.empty()) {
            return json_response(false, "ID пациента не указан");
        }

        try {
            int patient_id = std::stoi(patient_id_str);

            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return json_response(false, "Ошибка подключения к базе данных");
            }

            // Проверяем, есть ли активный прием для этого пациента
            pqxx::work txn(*conn);
            auto active_result = txn.exec_params(
                "SELECT id FROM patient_visits WHERE patient_id = $1 AND status = 'in_progress'",
                patient_id
            );

            if (active_result.empty()) {
                txn.abort();
                return json_response(false, "Сначала начните прием для этого пациента");
            }

            // Завершаем прием
            int visit_id = active_result[0]["id"].as<int>();

            txn.exec_params(
                "UPDATE patient_visits SET "
                "end_time = CURRENT_TIMESTAMP, "
                "status = 'completed', "
                "doctor_notes = $1 "
                "WHERE id = $2",
                doctor_notes,
                visit_id
            );

            txn.commit();
            std::cout << "✓ Прием для пациента ID " << patient_id << " завершен" << std::endl;

            return json_response(true, "Прием завершен");

        }
        catch (const std::exception& e) {
            std::cerr << "ОШИБКА при завершении приема: " << e.what() << std::endl;
            return json_response(false, "Ошибка базы данных: " + std::string(e.what()));
        }
    }

    // 14. API для получения истории приемов пациента
    if (method == "GET" && path.find("/api/visits/patient/") == 0) {
        std::cout << "=== ИСТОРИЯ ПРИЕМОВ ПАЦИЕНТА ===" << std::endl;

        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация");
        }

        std::string id_str = path.substr(20); // "/api/visits/patient/".length() = 20
        if (id_str.empty()) {
            return text_response("[]", "application/json");
        }

        try {
            int patient_id = std::stoi(id_str);

            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return text_response("[]", "application/json");
            }

            pqxx::work txn(*conn);
            auto result = txn.exec_params(
                "SELECT id, start_time, end_time, doctor_notes, status "
                "FROM patient_visits WHERE patient_id = $1 "
                "ORDER BY start_time DESC",
                patient_id
            );

            std::string json = "[";
            bool first = true;

            for (const auto& row : result) {
                if (!first) json += ",";
                first = false;

                json += "{";
                json += "\"id\":" + std::to_string(row["id"].as<int>());
                json += ",\"start_time\":\"" + row["start_time"].as<std::string>("") + "\"";
                json += ",\"end_time\":\"" + (row["end_time"].is_null() ? "" : row["end_time"].as<std::string>()) + "\"";
                json += ",\"doctor_notes\":\"" + escape_json(row["doctor_notes"].as<std::string>("")) + "\"";
                json += ",\"status\":\"" + row["status"].as<std::string>("") + "\"";
                json += "}";
            }

            json += "]";

            return text_response(json, "application/json");

        }
        catch (const std::exception& e) {
            std::cerr << "ОШИБКА при получении истории приемов: " << e.what() << std::endl;
            return text_response("[]", "application/json");
        }
    }

    // 15. API для получения отчета за месяц
    if (method == "GET" && path.find("/api/monthly_report/") == 0) {
        std::cout << "=== ПОЛУЧЕНИЕ ОТЧЕТА ЗА МЕСЯЦ ===" << std::endl;

        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация");
        }

        // Извлекаем год и месяц из пути: /api/monthly_report/2024-01
        std::string date_str = path.substr(20); // "/api/monthly_report/".length() = 20
        if (date_str.empty()) {
            return json_response(false, "Укажите месяц в формате YYYY-MM");
        }

        try {
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return text_response("[]", "application/json");
            }

            pqxx::work txn(*conn);

            // 1. Общая статистика за месяц
            std::string year_month = date_str + "%";

            // Количество пациентов за месяц
            auto patients_result = txn.exec_params(
                "SELECT COUNT(DISTINCT p.id) as patient_count, "
                "COUNT(DISTINCT CASE WHEN pv.status = 'completed' THEN pv.id END) as completed_visits "
                "FROM patients p "
                "LEFT JOIN patient_visits pv ON p.id = pv.patient_id "
                "AND pv.start_time::text LIKE $1",
                year_month
            );

            int patient_count = patients_result[0]["patient_count"].as<int>(0);
            int completed_visits = patients_result[0]["completed_visits"].as<int>(0);

            // 2. Диагнозы за месяц (из medical_history)
            auto diagnoses_result = txn.exec_params(
                "SELECT p.medical_history, COUNT(*) as count "
                "FROM patients p "
                "WHERE p.medical_history IS NOT NULL "
                "AND p.medical_history != '' "
                "AND EXISTS ("
                "  SELECT 1 FROM patient_visits pv "
                "  WHERE pv.patient_id = p.id "
                "  AND pv.start_time::text LIKE $1"
                ") "
                "GROUP BY p.medical_history "
                "ORDER BY count DESC",
                year_month
            );

            // 3. Статистика по дням
            auto daily_result = txn.exec_params(
                "SELECT DATE(pv.start_time) as visit_date, "
                "COUNT(*) as visits_count, "
                "COUNT(DISTINCT pv.patient_id) as patients_count "
                "FROM patient_visits pv "
                "WHERE pv.start_time::text LIKE $1 "
                "GROUP BY DATE(pv.start_time) "
                "ORDER BY visit_date",
                year_month
            );

            // 4. Самые частые типы анализов
            auto analyses_result = txn.exec_params(
                "SELECT pa.analysis_type, COUNT(*) as count "
                "FROM patient_analyses pa "
                "WHERE pa.analysis_date::text LIKE $1 "
                "GROUP BY pa.analysis_type "
                "ORDER BY count DESC "
                "LIMIT 10",
                year_month
            );

            // Формируем JSON ответ
            std::string json = "{";

            // Общая статистика
            json += "\"month\":\"" + date_str + "\"";
            json += ",\"patient_count\":" + std::to_string(patient_count);
            json += ",\"completed_visits\":" + std::to_string(completed_visits);

            // Диагнозы
            json += ",\"diagnoses\":[";
            bool first_diagnosis = true;
            for (const auto& row : diagnoses_result) {
                if (!first_diagnosis) json += ",";
                first_diagnosis = false;

                std::string diagnosis = row["medical_history"].as<std::string>("");
                // Ограничиваем длину диагноза для JSON
                if (diagnosis.length() > 200) {
                    diagnosis = diagnosis.substr(0, 200) + "...";
                }

                json += "{";
                json += "\"diagnosis\":\"" + escape_json(diagnosis) + "\"";
                json += ",\"count\":" + std::to_string(row["count"].as<int>(0));
                json += "}";
            }
            json += "]";

            // Статистика по дням
            json += ",\"daily_stats\":[";
            bool first_day = true;
            for (const auto& row : daily_result) {
                if (!first_day) json += ",";
                first_day = false;

                json += "{";
                json += "\"date\":\"" + row["visit_date"].as<std::string>("") + "\"";
                json += ",\"visits\":" + std::to_string(row["visits_count"].as<int>(0));
                json += ",\"patients\":" + std::to_string(row["patients_count"].as<int>(0));
                json += "}";
            }
            json += "]";

            // Анализы
            json += ",\"top_analyses\":[";
            bool first_analysis = true;
            for (const auto& row : analyses_result) {
                if (!first_analysis) json += ",";
                first_analysis = false;

                json += "{";
                json += "\"type\":\"" + escape_json(row["analysis_type"].as<std::string>("")) + "\"";
                json += ",\"count\":" + std::to_string(row["count"].as<int>(0));
                json += "}";
            }
            json += "]";

            json += "}";

            return text_response(json, "application/json");

        }
        catch (const std::exception& e) {
            std::cerr << "ОШИБКА при получении отчета: " << e.what() << std::endl;
            return json_response(false, "Ошибка при получении отчета: " + std::string(e.what()));
        }
    }

    // 16. API для генерации PDF отчета
    if (method == "GET" && path.find("/api/generate_report_pdf/") == 0) {
        std::cout << "=== ГЕНЕРАЦИЯ PDF ОТЧЕТА ===" << std::endl;

        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация");
        }

        std::string date_str = path.substr(24); // "/api/generate_report_pdf/".length() = 24

        try {
            // Генерируем HTML для отчета
            std::string html_content = generateMonthlyReportHTML(date_str);

            // Возвращаем HTML, который можно конвертировать в PDF на клиенте
            std::string response = "HTTP/1.1 200 OK\r\n";
            response += "Content-Type: text/html\r\n";
            response += "Content-Disposition: inline; filename=\"report_" + date_str + ".html\"\r\n";
            response += "Content-Length: " + std::to_string(html_content.length()) + "\r\n\r\n";
            response += html_content;

            return response;

        }
        catch (const std::exception& e) {
            std::cerr << "ОШИБКА при генерации отчета: " << e.what() << std::endl;
            return json_response(false, "Ошибка при генерации отчета");
        }
    }

    
    // 1. Обработка API login
    if (method == "POST" && path == "/api/login") {
        std::cout << "=== ОБРАБОТКА ВХОДА ===" << std::endl;
        
        if (body.empty()) {
            std::cout << "ОШИБКА: тело запроса пустое!" << std::endl;
            return json_response(false, "Ошибка: данные не получены");
        }
        
        // ПРОСТОЙ И НАДЕЖНЫЙ ПАРСИНГ
        std::string username, password;
        
        std::cout << "Body для парсинга: '" << body << "'" << std::endl;
        
        // Разбиваем по &
        size_t pos = 0;
        while (pos < body.length()) {
            size_t eq_pos = body.find('=', pos);
            if (eq_pos == std::string::npos) break;
            
            std::string key = body.substr(pos, eq_pos - pos);
            std::cout << "Найден ключ: '" << key << "'" << std::endl;
            
            // Ищем конец значения
            size_t amp_pos = body.find('&', eq_pos + 1);
            if (amp_pos == std::string::npos) {
                amp_pos = body.length();
            }
            
            std::string value = body.substr(eq_pos + 1, amp_pos - eq_pos - 1);
            std::cout << "Значение: '" << value << "'" << std::endl;
            
            // Декодируем URL-encoded
            std::string decoded_value;
            for (size_t i = 0; i < value.length(); ++i) {
                if (value[i] == '%' && i + 2 < value.length()) {
                    std::string hex = value.substr(i + 1, 2);
                    char decoded = (char)std::strtoul(hex.c_str(), nullptr, 16);
                    decoded_value += decoded;
                    i += 2;
                } else if (value[i] == '+') {
                    decoded_value += ' ';
                } else {
                    decoded_value += value[i];
                }
            }
            
            if (key == "username") {
                username = decoded_value;
            } else if (key == "password") {
                password = decoded_value;
            }
            
            pos = amp_pos + 1;
        }
        
        std::cout << "Извлечено: username='" << username << "', password='" << password << "'" << std::endl;
        
        if (username.empty() || password.empty()) {
            std::cout << "ОШИБКА: пустые поля!" << std::endl;
            return json_response(false, "Заполните все поля");
        }
        
        // Используем Auth для входа
        std::string session_id = Auth::login(username, password);
        
        if (!session_id.empty()) {
            std::cout << "Успешный вход, сессия: " << session_id << std::endl;
            
            std::string response = "HTTP/1.1 200 OK\r\n";
            response += "Content-Type: application/json\r\n";
            response += "Set-Cookie: session_id=" + session_id + "; HttpOnly; Path=/\r\n";
            
            std::string json = "{\"success\":true,\"redirect\":\"/dashboard.html\"}";
            response += "Content-Length: " + std::to_string(json.length()) + "\r\n\r\n";
            response += json;
            
            return response;
        } else {
            return json_response(false, "Неверный логин или пароль");
        }
    }
    
    // 2. Обработка API register
    if (method == "POST" && path == "/api/register") {
        std::cout << "=== РЕГИСТРАЦИЯ ===" << std::endl;
        
        if (body.empty()) {
            std::cout << "ОШИБКА: тело запроса пустое!" << std::endl;
            return json_response(false, "Ошибка: данные не получены");
        }
        
        // ПАРСИНГ для регистрации
        std::string username, email, password;
        
        // Разбиваем по &
        size_t pos = 0;
        while (pos < body.length()) {
            size_t eq_pos = body.find('=', pos);
            if (eq_pos == std::string::npos) break;
            
            std::string key = body.substr(pos, eq_pos - pos);
            
            // Ищем конец значения
            size_t amp_pos = body.find('&', eq_pos + 1);
            if (amp_pos == std::string::npos) {
                amp_pos = body.length();
            }
            
            std::string value = body.substr(eq_pos + 1, amp_pos - eq_pos - 1);
            
            // Декодируем URL-encoded
            std::string decoded_value;
            for (size_t i = 0; i < value.length(); ++i) {
                if (value[i] == '%' && i + 2 < value.length()) {
                    std::string hex = value.substr(i + 1, 2);
                    char decoded = (char)std::strtoul(hex.c_str(), nullptr, 16);
                    decoded_value += decoded;
                    i += 2;
                } else if (value[i] == '+') {
                    decoded_value += ' ';
                } else {
                    decoded_value += value[i];
                }
            }
            
            if (key == "username") {
                username = decoded_value;
            } else if (key == "email") {
                email = decoded_value;
            } else if (key == "password") {
                password = decoded_value;
            }
            
            pos = amp_pos + 1;
        }
        
        std::cout << "Извлечено: username='" << username << "', email='" << email << "', password='" << password << "'" << std::endl;
        
        // Проверка на пустоту
        if (username.empty() || email.empty() || password.empty()) {
            std::cout << "ОШИБКА: одно из полей пустое!" << std::endl;
            return json_response(false, "Заполните все поля");
        }
        
        // Проверяем, что пароль не слишком короткий
        if (password.length() < 6) {
            return json_response(false, "Пароль должен содержать минимум 6 символов");
        }
        
        // Используем Auth для регистрации
        bool success = Auth::register_user(username, email, password);
        
        if (success) {
            return json_response(true, "Регистрация успешна! Теперь войдите в систему.");
        } else {
            return json_response(false, "Ошибка регистрации. Возможно, пользователь уже существует.");
        }
    }
    
    // 3. API для добавления пациента
    if (method == "POST" && path == "/api/patients") {
        std::cout << "=== ДОБАВЛЕНИЕ ПАЦИЕНТА ===" << std::endl;
        
        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация", "/login.html");
        }
        
        if (body.empty()) {
            return json_response(false, "Данные пациента не получены");
        }
        
        std::cout << "Body для пациента: '" << body << "'" << std::endl;
        
        // Парсинг для пациента
        std::map<std::string, std::string> params;
        
        // Разбиваем по &
        size_t pos = 0;
        while (pos < body.length()) {
            size_t eq_pos = body.find('=', pos);
            if (eq_pos == std::string::npos) break;
            
            std::string key = body.substr(pos, eq_pos - pos);
            
            // Ищем конец значения
            size_t amp_pos = body.find('&', eq_pos + 1);
            if (amp_pos == std::string::npos) {
                amp_pos = body.length();
            }
            
            std::string value = body.substr(eq_pos + 1, amp_pos - eq_pos - 1);
            
            // Декодируем URL-encoded С ПОДДЕРЖКОЙ UTF-8
            std::string decoded_value;
            for (size_t i = 0; i < value.length(); ++i) {
                if (value[i] == '%' && i + 2 < value.length()) {
                    std::string hex = value.substr(i + 1, 2);
                    unsigned int byte;
                    try {
                        byte = std::stoi(hex, nullptr, 16);
                    } catch (...) {
                        byte = '?';
                    }
                    decoded_value += static_cast<char>(byte);
                    i += 2;
                } else if (value[i] == '+') {
                    decoded_value += ' ';
                } else {
                    decoded_value += value[i];
                }
            }
            
            std::cout << "Параметр: '" << key << "' = '" << decoded_value << "'" << std::endl;
            params[key] = decoded_value;
            pos = amp_pos + 1;
        }
        
        // Проверяем обязательные поля
        std::string last_name = params["lastName"];
        std::string first_name = params["firstName"];
        std::string birth_date = params["birthDate"];
        
        if (last_name.empty() || first_name.empty() || birth_date.empty()) {
            return json_response(false, "Фамилия, имя и дата рождения обязательны");
        }
        
        try {
            // Получаем соединение с БД
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return json_response(false, "Ошибка подключения к базе данных");
            }
            
            // Выводим данные для отладки
            std::cout << "Данные пациента для вставки:" << std::endl;
            std::cout << "  first_name: " << first_name << std::endl;
            std::cout << "  last_name: " << last_name << std::endl;
            std::cout << "  middle_name: " << params["middleName"] << std::endl;
            std::cout << "  birth_date: " << birth_date << std::endl;
            
            // Вставляем пациента в БД
            pqxx::work txn(*conn);
            
            txn.exec_params(
                "INSERT INTO patients (first_name, last_name, middle_name, birth_date, gender, phone, address, email, insurance_number, medical_history) "
                "VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10)",
                first_name,
                last_name,
                params["middleName"],
                birth_date,
                params["gender"],
                params["phone"],
                params["address"],
                params["email"],
                params["insuranceNumber"],
                params["medicalHistory"]
            );
            
            txn.commit();
            std::cout << "✓ Пациент добавлен в БД" << std::endl;
            
            return json_response(true, "Пациент успешно добавлен", "/patients_list.html");
            
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при добавлении пациента: " << e.what() << std::endl;
            return json_response(false, "Ошибка базы данных: " + std::string(e.what()));
        }
    }
    
    // 4. API для получения списка пациентов
    if (method == "GET" && path == "/api/patients") {
        std::cout << "=== ПОЛУЧЕНИЕ СПИСКА ПАЦИЕНТОВ ===" << std::endl;
        
        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация");
        }
        
        try {
            // Получаем соединение с БД
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return text_response("[]", "application/json");
            }
            
            // Получаем пациентов из БД
            pqxx::work txn(*conn);
            auto result = txn.exec(
                "SELECT id, first_name, last_name, middle_name, birth_date, gender, phone, address "
                "FROM patients ORDER BY last_name, first_name"
            );
            
            // Формируем JSON ответ
            std::string json = "[";
            bool first = true;
            
            for (const auto& row : result) {
                if (!first) json += ",";
                first = false;
                
                json += "{";
                json += "\"id\":" + std::to_string(row["id"].as<int>());
                json += ",\"firstName\":\"" + row["first_name"].as<std::string>("") + "\"";
                json += ",\"lastName\":\"" + row["last_name"].as<std::string>("") + "\"";
                json += ",\"middleName\":\"" + row["middle_name"].as<std::string>("") + "\"";
                json += ",\"birthDate\":\"" + row["birth_date"].as<std::string>("") + "\"";
                json += ",\"gender\":\"" + row["gender"].as<std::string>("") + "\"";
                json += ",\"phone\":\"" + row["phone"].as<std::string>("") + "\"";
                json += ",\"address\":\"" + row["address"].as<std::string>("") + "\"";
                json += "}";
            }
            
            json += "]";
            
            return text_response(json, "application/json");
            
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при получении пациентов: " << e.what() << std::endl;
            return text_response("[]", "application/json");
        }
    }
    
    // 5. API для получения одного пациента по ID
    if (method == "GET" && path.find("/api/patients/") == 0) {
        std::cout << "=== ПОЛУЧЕНИЕ ОДНОГО ПАЦИЕНТА ===" << std::endl;
        
        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация");
        }
        
        // Извлекаем ID из пути
        std::string id_str = path.substr(14); // "/api/patients/".length() = 14
        if (id_str.empty()) {
            return json_response(false, "ID пациента не указан");
        }
        
        try {
            int patient_id = std::stoi(id_str);
            
            // Получаем соединение с БД
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return text_response("{}", "application/json");
            }
            
            // Получаем пациента из БД
            pqxx::work txn(*conn);
            auto result = txn.exec_params(
                "SELECT id, first_name, last_name, middle_name, birth_date, gender, phone, address, "
                "email, insurance_number, medical_history, created_at "
                "FROM patients WHERE id = $1",
                patient_id
            );
            
            if (result.empty()) {
                return text_response("{}", "application/json");
            }
            
            const auto& row = result[0];
            
            // Формируем JSON ответ
            std::string json = "{";
            json += "\"id\":" + std::to_string(row["id"].as<int>());
            json += ",\"firstName\":\"" + row["first_name"].as<std::string>("") + "\"";
            json += ",\"lastName\":\"" + row["last_name"].as<std::string>("") + "\"";
            json += ",\"middleName\":\"" + row["middle_name"].as<std::string>("") + "\"";
            json += ",\"birthDate\":\"" + row["birth_date"].as<std::string>("") + "\"";
            json += ",\"gender\":\"" + row["gender"].as<std::string>("") + "\"";
            json += ",\"phone\":\"" + row["phone"].as<std::string>("") + "\"";
            json += ",\"address\":\"" + row["address"].as<std::string>("") + "\"";
            json += ",\"email\":\"" + row["email"].as<std::string>("") + "\"";
            json += ",\"insuranceNumber\":\"" + row["insurance_number"].as<std::string>("") + "\"";
            json += ",\"medicalHistory\":\"" + escape_json(row["medical_history"].as<std::string>("")) + "\"";
            json += ",\"createdAt\":\"" + row["created_at"].as<std::string>("") + "\"";
            json += "}";
            
            return text_response(json, "application/json");
            
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при получении пациента: " << e.what() << std::endl;
            return text_response("{}", "application/json");
        }
    }
    
    // 6. API для обновления пациента
    if (method == "PUT" && path.find("/api/patients/") == 0) {
        std::cout << "=== ОБНОВЛЕНИЕ ПАЦИЕНТА ===" << std::endl;
        
        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация", "/login.html");
        }
        
        if (body.empty()) {
            return json_response(false, "Данные пациента не получены");
        }
        
        // Извлекаем ID из пути
        std::string id_str = path.substr(14); // "/api/patients/".length() = 14
        if (id_str.empty()) {
            return json_response(false, "ID пациента не указан");
        }
        
        std::cout << "Body для обновления пациента: '" << body << "'" << std::endl;
        
        // Парсинг данных пациента
        std::map<std::string, std::string> params;
        
        // Разбиваем по &
        size_t pos = 0;
        while (pos < body.length()) {
            size_t eq_pos = body.find('=', pos);
            if (eq_pos == std::string::npos) break;
            
            std::string key = body.substr(pos, eq_pos - pos);
            
            // Ищем конец значения
            size_t amp_pos = body.find('&', eq_pos + 1);
            if (amp_pos == std::string::npos) {
                amp_pos = body.length();
            }
            
            std::string value = body.substr(eq_pos + 1, amp_pos - eq_pos - 1);
            
            // Декодируем URL-encoded
            std::string decoded_value;
            for (size_t i = 0; i < value.length(); ++i) {
                if (value[i] == '%' && i + 2 < value.length()) {
                    std::string hex = value.substr(i + 1, 2);
                    unsigned int byte;
                    try {
                        byte = std::stoi(hex, nullptr, 16);
                    } catch (...) {
                        byte = '?';
                    }
                    decoded_value += static_cast<char>(byte);
                    i += 2;
                } else if (value[i] == '+') {
                    decoded_value += ' ';
                } else {
                    decoded_value += value[i];
                }
            }
            
            params[key] = decoded_value;
            pos = amp_pos + 1;
        }
        
        // Проверяем обязательные поля
        std::string last_name = params["lastName"];
        std::string first_name = params["firstName"];
        std::string birth_date = params["birthDate"];
        
        if (last_name.empty() || first_name.empty() || birth_date.empty()) {
            return json_response(false, "Фамилия, имя и дата рождения обязательны");
        }
        
        try {
            int patient_id = std::stoi(id_str);
            
            // Получаем соединение с БД
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return json_response(false, "Ошибка подключения к базе данных");
            }
            
            // Обновляем пациента в БД
            pqxx::work txn(*conn);
            
            txn.exec_params(
                "UPDATE patients SET "
                "first_name = $1, "
                "last_name = $2, "
                "middle_name = $3, "
                "birth_date = $4, "
                "gender = $5, "
                "phone = $6, "
                "address = $7, "
                "email = $8, "
                "insurance_number = $9, "
                "medical_history = $10 "
                "WHERE id = $11",
                first_name,
                last_name,
                params["middleName"],
                birth_date,
                params["gender"],
                params["phone"],
                params["address"],
                params["email"],
                params["insuranceNumber"],
                params["medicalHistory"],
                patient_id
            );
            
            txn.commit();
            std::cout << "✓ Пациент ID " << patient_id << " обновлен в БД" << std::endl;
            
            return json_response(true, "Данные пациента успешно обновлены");
            
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при обновлении пациента: " << e.what() << std::endl;
            return json_response(false, "Ошибка базы данных: " + std::string(e.what()));
        }
    }
    
    // 7. API для удаления пациента
    if (method == "DELETE" && path.find("/api/patients/") == 0) {
        std::cout << "=== УДАЛЕНИЕ ПАЦИЕНТА ===" << std::endl;
        
        // Проверяем авторизацию
        auto cookie_it = headers.find("Cookie");
        if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
            return json_response(false, "Требуется авторизация", "/login.html");
        }
        
        // Извлекаем ID из пути
        std::string id_str = path.substr(14); // "/api/patients/".length() = 14
        if (id_str.empty()) {
            return json_response(false, "ID пациента не указан");
        }
        
        try {
            int patient_id = std::stoi(id_str);
            
            // Получаем соединение с БД
            auto* conn = Database::getInstance().get_connection();
            if (!conn || !conn->is_open()) {
                return json_response(false, "Ошибка подключения к базе данных");
            }
            
            // Удаляем пациента из БД
            pqxx::work txn(*conn);
            
            txn.exec_params(
                "DELETE FROM patients WHERE id = $1",
                patient_id
            );
            
            txn.commit();
            std::cout << "✓ Пациент ID " << patient_id << " удален из БД" << std::endl;
            
            return json_response(true, "Пациент успешно удален");
            
        } catch (const std::exception& e) {
            std::cerr << "ОШИБКА при удалении пациента: " << e.what() << std::endl;
            return json_response(false, "Ошибка базы данных: " + std::string(e.what()));
        }
    }
    
    // 8. API для проверки сессии
    if (method == "GET" && path == "/api/check_session") {
        auto cookie_it = headers.find("Cookie");
        bool is_auth = (cookie_it != headers.end() && check_auth(cookie_it->second));
        
        return text_response(
            "{\"authenticated\":" + std::string(is_auth ? "true" : "false") + "}",
            "application/json"
        );
    }
    
    // 9. API для выхода
    if (method == "GET" && path == "/api/logout") {
        auto cookie_it = headers.find("Cookie");
        if (cookie_it != headers.end()) {
            std::string session_id = extract_session_id(cookie_it->second);
            if (!session_id.empty()) {
                Auth::sessions.erase(session_id);
            }
        }
        
        std::string response = "HTTP/1.1 302 Found\r\n";
        response += "Location: /\r\n";
        response += "Set-Cookie: session_id=; Path=/; Expires=Thu, 01 Jan 1970 00:00:00 GMT\r\n";
        response += "\r\n";
        
        return response;
    }
    
    // 10. API для получения файла (альтернативный путь)
    if (method == "GET" && path.find("/api/file/") == 0) {
        std::string filename = path.substr(10); // "/api/file/".length() = 10
        
        std::string filepath = "uploads/" + filename;
        
        if (!fs::exists(filepath)) {
            return html_response("<h1>404 - Файл не найден</h1>", 404);
        }
        
        std::ifstream file(filepath, std::ios::binary);
        if (!file) {
            return html_response("<h1>500 - Ошибка чтения файла</h1>", 500);
        }
        
        std::string content((std::istreambuf_iterator<char>(file)), 
                           std::istreambuf_iterator<char>());
        
        std::string response = "HTTP/1.1 200 OK\r\n";
        response += "Content-Type: application/octet-stream\r\n";
        response += "Content-Disposition: inline\r\n";
        response += "Content-Length: " + std::to_string(content.length()) + "\r\n\r\n";
        response += content;
        
        return response;
    }
    
    // 11. Статические файлы с проверкой авторизации
    if (method == "GET") {
        std::string file_path = path;
        if (file_path == "/" || file_path.empty()) {
            file_path = "/index.html";
        }
        
        // УДАЛИТЬ параметры запроса из пути к файлу
        size_t question_mark = file_path.find('?');
        if (question_mark != std::string::npos) {
            file_path = file_path.substr(0, question_mark);
        }
        
        // Список защищенных страниц (требуют авторизации)
        std::vector<std::string> protected_pages = {
            "/dashboard.html",
            "/patients_list.html",
            "/patients.html",
            "/patient_form.html"
        };
        
        // Проверяем, защищена ли страница
        bool is_protected = false;
        for (const auto& page : protected_pages) {
            if (file_path == page) {
                is_protected = true;
                break;
            }
        }
        
        // Если страница защищена, проверяем авторизацию
        if (is_protected) {
            auto cookie_it = headers.find("Cookie");
            if (cookie_it == headers.end() || !check_auth(cookie_it->second)) {
                // Перенаправляем на страницу входа
                std::string response = "HTTP/1.1 302 Found\r\n";
                response += "Location: /login.html\r\n";
                response += "\r\n";
                return response;
            }
        }
        
        // Обслуживаем статический файл
        std::string filepath = "html" + file_path;
        std::ifstream file(filepath, std::ios::binary);
        
        if (file) {
            std::string content((std::istreambuf_iterator<char>(file)), 
                               std::istreambuf_iterator<char>());
            
            std::string content_type = "text/html";
            if (file_path.find(".css") != std::string::npos) {
                content_type = "text/css";
            } else if (file_path.find(".js") != std::string::npos) {
                content_type = "application/javascript";
            } else if (file_path.find(".png") != std::string::npos) {
                content_type = "image/png";
            } else if (file_path.find(".jpg") != std::string::npos || file_path.find(".jpeg") != std::string::npos) {
                content_type = "image/jpeg";
            } else if (file_path.find(".ico") != std::string::npos) {
                content_type = "image/x-icon";
            } else if (file_path.find(".svg") != std::string::npos) {
                content_type = "image/svg+xml";
            }
            
            std::string response = "HTTP/1.1 200 OK\r\n";
            response += "Content-Type: " + content_type + "\r\n";
            response += "Content-Length: " + std::to_string(content.length()) + "\r\n";
            response += "\r\n";
            response += content;
            
            return response;
        }
        
        // Если файл не найден - пробуем альтернативный путь
        if (file_path == "/dashboard.html") {
            filepath = "html/dashboard.html";
            file.open(filepath, std::ios::binary);
            
            if (file) {
                std::string content((std::istreambuf_iterator<char>(file)), 
                                   std::istreambuf_iterator<char>());
                
                std::string response = "HTTP/1.1 200 OK\r\n";
                response += "Content-Type: text/html\r\n";
                response += "Content-Length: " + std::to_string(content.length()) + "\r\n";
                response += "\r\n";
                response += content;
                
                return response;
            }
        }
        
        // Если файл не найден
        std::cout << "Файл не найден: " << filepath << std::endl;
        std::string not_found = "<html><body><h1>404 Not Found</h1><p>Страница не найдена: " + file_path + "</p>";
        not_found += "<p>Проверьте наличие файла: " + filepath + "</p>";
        not_found += "<p><a href=\"/\">Перейти на главную</a></p>";
        not_found += "</body></html>";
        return html_response(not_found, 404);
    }

   
    
    // 12. По умолчанию
    std::string default_response = "<html><body>"
                                  "<h1>Медицинская система</h1>"
                                  "<p>Сервер работает. Используйте веб-интерфейс.</p>"
                                  "<p><a href=\"/\">Перейти на главную</a></p>"
                                  "</body></html>";
    
    return html_response(default_response);
}
