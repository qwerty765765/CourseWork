#pragma once
#include <boost/asio.hpp>
#include <string>
#include <thread>
#include <memory>
#include <vector>

using boost::asio::ip::tcp;

class HttpServer {
private:
    boost::asio::io_context io_context;
    tcp::acceptor acceptor;
    std::vector<std::thread> threads;
    bool is_running;
    
    void start_accept();
    void handle_request(tcp::socket socket);
    
public:
    HttpServer(unsigned short port);
    ~HttpServer();
    
    void start();
    void stop();
};
