-- Создаем базу данных если не существует
SELECT 'CREATE DATABASE medical_db'
WHERE NOT EXISTS (SELECT FROM pg_database WHERE datname = 'medical_db')\gexec

-- Подключаемся к базе
\c medical_db;

-- Создаем пользователя если не существует
DO $$
BEGIN
    IF NOT EXISTS (SELECT FROM pg_roles WHERE rolname = 'medical_user') THEN
        CREATE USER medical_user WITH PASSWORD 'secure_password_123';
    END IF;
END
$$;

-- Даем права
GRANT ALL PRIVILEGES ON DATABASE medical_db TO medical_user;

-- Создаем таблицы
CREATE TABLE IF NOT EXISTS users (
    id SERIAL PRIMARY KEY,
    username VARCHAR(50) UNIQUE NOT NULL,
    email VARCHAR(100) UNIQUE NOT NULL,
    password_hash VARCHAR(255) NOT NULL,
    salt VARCHAR(50) NOT NULL,
    role VARCHAR(20) DEFAULT 'doctor',
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

-- Вставляем тестового пользователя (пароль: doctor123)
INSERT INTO users (username, email, password_hash, salt, role) 
VALUES ('doctor', 'doctor@hospital.local', 
        'a665a45920422f9d417e4867efdc4fb8a04a1f3fff1fa07e998e86f7f7a27ae3',
        'somesalt', 'admin')
ON CONFLICT (username) DO NOTHING;
