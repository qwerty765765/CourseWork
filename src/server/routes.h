#pragma once
#include <string>
#include <map>

std::string handle_http_request(const std::string& request);
std::string extract_session_id(const std::string& cookie);
bool check_auth(const std::string& cookie);
