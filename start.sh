#!/bin/bash

echo "=== Запуск медицинской системы ==="

# Проверка Docker
if ! command -v docker &> /dev/null; then
    echo "Ошибка: Docker не установлен"
    exit 1
fi

# Проверка docker-compose
if ! command -v docker-compose &> /dev/null; then
    echo "Ошибка: docker-compose не установлен"
    exit 1
fi

# Сборка и запуск
echo "1. Сборка контейнеров..."
docker-compose build

echo "2. Запуск системы..."
docker-compose up -d

echo "3. Проверка статуса..."
sleep 5
docker-compose ps

echo "=== Система запущена! ==="
echo "Доступно по адресу: http://localhost:8080"
echo "Тестовый пользователь: doctor / doctor123"
echo ""
echo "Для просмотра логов: docker-compose logs -f"
echo "Для остановки: docker-compose down"
