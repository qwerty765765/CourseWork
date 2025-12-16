#pragma once
#include <string>

struct Patient {
    int id;
    std::string first_name;
    std::string last_name;
    std::string middle_name;
    std::string birth_date;
    std::string gender;
    std::string address;
    std::string phone;
    std::string email;
    std::string insurance_number;
    std::string medical_history;
    int created_by;
    std::string created_at;
    
    Patient() : id(0), created_by(0) {}
    
    std::string full_name() const {
        return last_name + " " + first_name + " " + middle_name;
    }
};
