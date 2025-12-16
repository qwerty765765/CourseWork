-- Устанавливаем кодировку UTF-8 для скрипта
SET client_encoding = 'UTF8';

-- Создаем базу данных с кодировкой UTF-8 если не существует
SELECT 'CREATE DATABASE medical_db WITH ENCODING ''UTF8'' LC_COLLATE ''ru_RU.UTF-8'' LC_CTYPE ''ru_RU.UTF-8'''
WHERE NOT EXISTS (SELECT FROM pg_database WHERE datname = 'medical_db')\gexec

-- Подключаемся к базе medical_db
\c medical_db;

-- Устанавливаем кодировку UTF-8 для текущего соединения
SET client_encoding = 'UTF8';

-- Создаем пользователя medical_user если не существует
DO $$
BEGIN
    IF NOT EXISTS (SELECT FROM pg_roles WHERE rolname = 'medical_user') THEN
        CREATE USER medical_user WITH PASSWORD 'secure_password_123';
    END IF;
END
$$;

-- Даем права на ВСЕ таблицы в схеме public
GRANT ALL PRIVILEGES ON ALL TABLES IN SCHEMA public TO medical_user;
GRANT ALL PRIVILEGES ON ALL SEQUENCES IN SCHEMA public TO medical_user;
GRANT ALL PRIVILEGES ON ALL FUNCTIONS IN SCHEMA public TO medical_user;

-- Даем права на будущие таблицы тоже
ALTER DEFAULT PRIVILEGES IN SCHEMA public GRANT ALL ON TABLES TO medical_user;
ALTER DEFAULT PRIVILEGES IN SCHEMA public GRANT ALL ON SEQUENCES TO medical_user;
ALTER DEFAULT PRIVILEGES IN SCHEMA public GRANT ALL ON FUNCTIONS TO medical_user;

-- Даем доступ к базе данных
GRANT CONNECT ON DATABASE medical_db TO medical_user;
GRANT CREATE ON DATABASE medical_db TO medical_user;

-- ДАЕМ ПРАВА НА СОЗДАНИЕ ТАБЛИЦ В СХЕМЕ PUBLIC
GRANT CREATE ON SCHEMA public TO medical_user;
GRANT USAGE ON SCHEMA public TO medical_user;

-- Создаем таблицы
CREATE TABLE IF NOT EXISTS users (
    id SERIAL PRIMARY KEY,
    username VARCHAR(50) UNIQUE NOT NULL,
    email VARCHAR(100) UNIQUE NOT NULL,
    password_hash VARCHAR(255) NOT NULL,
    salt VARCHAR(50) NOT NULL,
    role VARCHAR(20) DEFAULT 'doctor',
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    last_login TIMESTAMP
);

-- Создаем таблицу пациентов
CREATE TABLE IF NOT EXISTS patients (
    id SERIAL PRIMARY KEY,
    first_name VARCHAR(100) NOT NULL,
    last_name VARCHAR(100) NOT NULL,
    middle_name VARCHAR(100),
    birth_date DATE NOT NULL,
    gender VARCHAR(20),
    phone VARCHAR(30),
    address TEXT,
    email VARCHAR(150),
    insurance_number VARCHAR(100),
    medical_history TEXT,
    created_by INTEGER REFERENCES users(id),
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

-- Создаем таблицу для приемов пациентов
CREATE TABLE IF NOT EXISTS patient_visits (
    id SERIAL PRIMARY KEY,
    patient_id INTEGER REFERENCES patients(id) ON DELETE CASCADE,
    start_time TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    end_time TIMESTAMP,
    doctor_notes TEXT,
    status VARCHAR(20) DEFAULT 'in_progress' CHECK (status IN ('waiting', 'in_progress', 'completed')),
    created_by INTEGER REFERENCES users(id),
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

-- Создаем таблицу для медицинских изображений (снимков)
CREATE TABLE IF NOT EXISTS patient_images (
    id SERIAL PRIMARY KEY,
    patient_id INTEGER REFERENCES patients(id) ON DELETE CASCADE,
    filename VARCHAR(255) NOT NULL,
    file_type VARCHAR(100),
    description TEXT,
    file_size INTEGER,
    upload_date TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    file_path VARCHAR(500), -- путь к файлу на диске
    thumbnail_path VARCHAR(500) -- путь к миниатюре
);

-- Создаем таблицу для анализов
CREATE TABLE IF NOT EXISTS patient_analyses (
    id SERIAL PRIMARY KEY,
    patient_id INTEGER REFERENCES patients(id) ON DELETE CASCADE,
    analysis_type VARCHAR(100) NOT NULL,
    analysis_date DATE NOT NULL DEFAULT CURRENT_DATE,
    results TEXT NOT NULL,
    doctor_notes TEXT,
    created_by INTEGER REFERENCES users(id),
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

-- Создаем индексы
CREATE INDEX IF NOT EXISTS idx_users_username ON users(username);
CREATE INDEX IF NOT EXISTS idx_users_email ON users(email);
CREATE INDEX IF NOT EXISTS idx_patients_name ON patients(last_name, first_name);
CREATE INDEX IF NOT EXISTS idx_patients_phone ON patients(phone);
CREATE INDEX IF NOT EXISTS idx_patients_created_at ON patients(created_at);
CREATE INDEX IF NOT EXISTS idx_patient_visits_status ON patient_visits(status);
CREATE INDEX IF NOT EXISTS idx_patient_visits_patient ON patient_visits(patient_id);
CREATE INDEX IF NOT EXISTS idx_patient_visits_time ON patient_visits(start_time);
CREATE INDEX IF NOT EXISTS idx_patient_images_patient ON patient_images(patient_id);
CREATE INDEX IF NOT EXISTS idx_patient_analyses_patient ON patient_analyses(patient_id);
CREATE INDEX IF NOT EXISTS idx_patient_analyses_date ON patient_analyses(analysis_date);

-- Создаем тестового пользователя
INSERT INTO users (username, email, password_hash, salt, role) 
SELECT 'doctor', 'doctor@hospital.com', 
       '2e9e97b9f6a8d3c7b1a5f4e8d2c9b8a7', -- хеш для пароля 'doctor123'
       'testsalt123',
       'doctor'
WHERE NOT EXISTS (SELECT 1 FROM users WHERE username = 'doctor');

-- Вставляем тестовых пациентов
INSERT INTO patients (first_name, last_name, middle_name, birth_date, gender, phone, address, email, insurance_number, medical_history) VALUES
('Иван', 'Иванов', 'Иванович', '1980-05-15', 'Мужской', '+7 (999) 123-45-67', 'ул. Ленина, д. 1, кв. 10', 'ivan@mail.ru', '1234567890', 'Гипертония, аллергия на пенициллин'),
('Мария', 'Петрова', 'Сергеевна', '1990-08-22', 'Женский', '+7 (999) 987-65-43', 'ул. Пушкина, д. 5, кв. 20', 'maria@mail.ru', '0987654321', 'Бронхиальная астма'),
('Алексей', 'Сидоров', 'Петрович', '1975-11-30', 'Мужской', '+7 (999) 456-78-90', 'пр. Мира, д. 10, кв. 30', 'alex@mail.ru', '1122334455', 'Сахарный диабет 2 типа')
ON CONFLICT DO NOTHING;

-- Вставляем тестовые анализы
INSERT INTO patient_analyses (patient_id, analysis_type, analysis_date, results, doctor_notes) VALUES
(1, 'Общий анализ крови', '2024-01-15', 'Гемоглобин: 145 г/л, Эритроциты: 4.5 млн/мкл, Лейкоциты: 6.8 тыс/мкл', 'Показатели в норме'),
(1, 'Биохимический анализ', '2024-01-15', 'Глюкоза: 5.4 ммоль/л, Холестерин: 5.2 ммоль/л', 'Незначительно повышен холестерин'),
(2, 'Общий анализ мочи', '2024-01-10', 'Цвет: соломенный, Прозрачность: полная, Белок: отрицательно', 'Норма'),
(3, 'ЭКГ', '2024-01-05', 'Синусовый ритм, 75 уд/мин, Без патологий', 'Нормальная ЭКГ')
ON CONFLICT DO NOTHING;

-- Вставляем тестовые приемы
INSERT INTO patient_visits (patient_id, start_time, end_time, doctor_notes, status) VALUES
(1, NOW() - INTERVAL '2 hours', NOW() - INTERVAL '1.5 hours', 'Жалобы на головную боль, давление в норме', 'completed'),
(2, NOW() - INTERVAL '1 hour', NOW() - INTERVAL '30 minutes', 'Плановый осмотр, все показатели в норме', 'completed'),
(3, NOW() - INTERVAL '10 minutes', NULL, 'Идет прием', 'in_progress')
ON CONFLICT DO NOTHING;

-- Проверяем созданные таблицы
\dt

-- Выводим информацию о пациентах для проверки
SELECT id, first_name, last_name, birth_date, gender, phone FROM patients ORDER BY id;

-- Выводим информацию о приемах
SELECT id, patient_id, start_time, end_time, status FROM patient_visits ORDER BY start_time DESC;

