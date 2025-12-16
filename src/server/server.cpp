#include "server.h"
#include "routes.h" 
#include "../database/database.h"
#include <iostream>
#include <sstream>
#include <regex>
#include <fstream>

using boost::asio::ip::tcp;

HttpServer::HttpServer(unsigned short port) 
    : acceptor(io_context, tcp::endpoint(tcp::v4(), port)),
      is_running(false) {
}

HttpServer::~HttpServer() {
    stop();
}

void HttpServer::start() {
    is_running = true;
    start_accept();
    
    // Запускаем пул потоков (4 потока для 100 пользователей)
    unsigned int thread_count = 4;
    
    for (unsigned int i = 0; i < thread_count; ++i) {
        threads.emplace_back([this]() {
            io_context.run();
        });
    }
}

void HttpServer::stop() {
    is_running = false;
    io_context.stop();
    for (auto& thread : threads) {
        if (thread.joinable()) {
            thread.join();
        }
    }
}

void HttpServer::start_accept() {
    auto socket = std::make_shared<tcp::socket>(io_context);
    
    acceptor.async_accept(*socket, [this, socket](boost::system::error_code ec) {
        if (!ec) {
            std::thread([this, sock = std::move(*socket)]() mutable {
                handle_request(std::move(sock));
            }).detach();
        }
        if (is_running) {
            start_accept();
        }
    });
}

void HttpServer::handle_request(tcp::socket socket) {
    try {
        boost::asio::streambuf buffer;
        boost::system::error_code ec;
        
        // Читаем заголовки (до \r\n\r\n)
        size_t bytes_read = boost::asio::read_until(socket, buffer, "\r\n\r\n", ec);
        (void)bytes_read;  // Добавляем эту строку для подавления предупреждения
        
        if (ec && ec != boost::asio::error::eof) {
            throw boost::system::system_error(ec);
        }
        
        std::string request;
        std::istream stream(&buffer);
        std::string line;
        
        // Читаем строку запроса
        std::getline(stream, line);
        request += line;
        
        // Читаем заголовки
        while (std::getline(stream, line)) {
            if (line.empty() || line == "\r") {
                break;
            }
            request += "\n" + line;
        }
        
        // Определяем Content-Length
        size_t content_length = 0;
        std::regex cl_regex("Content-Length:\\s*(\\d+)", std::regex::icase);
        std::smatch match;
        
        if (std::regex_search(request, match, cl_regex)) {
            content_length = std::stoul(match[1]);
        }
        
        // Если есть тело запроса, читаем его
        if (content_length > 0) {
            // Уже прочитали часть в buffer
            size_t remaining = buffer.size();
            
            if (remaining < content_length) {
                // Читаем оставшиеся данные
                boost::asio::read(socket, buffer, 
                    boost::asio::transfer_exactly(content_length - remaining), ec);
            }
        }
        
        // Получаем полный запрос
        std::string full_request(boost::asio::buffers_begin(buffer.data()),
                                boost::asio::buffers_end(buffer.data()));
        
        // Добавляем заголовки если их нет
        if (full_request.find("HTTP/") != 0) {
            full_request = request + "\r\n\r\n" + full_request;
        }
        
        // Обработка запроса через routes
        std::string response = handle_http_request(full_request);
        
        // Отправляем ответ
        boost::asio::write(socket, boost::asio::buffer(response), ec);
        
    } catch (const std::exception& e) {
        std::cerr << "Ошибка обработки запроса: " << e.what() << std::endl;
    }
}
