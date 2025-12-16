-- Создание таблицы для приемов пациентов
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

-- Создание индексов
CREATE INDEX IF NOT EXISTS idx_patient_visits_status ON patient_visits(status);
CREATE INDEX IF NOT EXISTS idx_patient_visits_patient ON patient_visits(patient_id);
CREATE INDEX IF NOT EXISTS idx_patient_visits_time ON patient_visits(start_time);

-- Вставка тестовых данных (опционально)
INSERT INTO patient_visits (patient_id, start_time, end_time, doctor_notes, status) VALUES
(1, '2024-01-15 09:00:00', '2024-01-15 09:30:00', 'Жалобы на головную боль, давление в норме', 'completed'),
(2, '2024-01-15 10:00:00', '2024-01-15 10:45:00', 'Плановый осмотр, все показатели в норме', 'completed'),
(3, '2024-01-15 11:00:00', NULL, 'Идет прием', 'in_progress')
ON CONFLICT DO NOTHING;
