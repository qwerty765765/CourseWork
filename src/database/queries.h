#pragma once
#include <string>

namespace Queries {
    const std::string CREATE_USERS_TABLE = R"(
        CREATE TABLE IF NOT EXISTS users (
            id SERIAL PRIMARY KEY,
            username VARCHAR(50) UNIQUE NOT NULL,
            email VARCHAR(100) UNIQUE NOT NULL,
            password_hash VARCHAR(255) NOT NULL,
            salt VARCHAR(50) NOT NULL,
            role VARCHAR(20) DEFAULT 'doctor',
            created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
        )
    )";

    const std::string CREATE_PATIENTS_TABLE = R"(
        CREATE TABLE IF NOT EXISTS patients (
            id SERIAL PRIMARY KEY,
            first_name VARCHAR(50) NOT NULL,
            last_name VARCHAR(50) NOT NULL,
            middle_name VARCHAR(50),
            birth_date DATE NOT NULL,
            gender VARCHAR(10),
            address TEXT,
            phone VARCHAR(20),
            email VARCHAR(100),
            insurance_number VARCHAR(50),
            medical_history TEXT,
            created_by INTEGER REFERENCES users(id),
            created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
        )
    )";

    const std::string INSERT_TEST_USER = R"(
        INSERT INTO users (username, email, password_hash, salt, role) 
        VALUES ('doctor', 'doctor@hospital.local', 
                'a665a45920422f9d417e4867efdc4fb8a04a1f3fff1fa07e998e86f7f7a27ae3',
                'somesalt', 'admin')
        ON CONFLICT (username) DO NOTHING
    )";
}
