FROM ubuntu:22.04

# Устанавливаем переменные окружения для UTF-8
ENV LANG ru_RU.UTF-8
ENV LANGUAGE ru_RU:ru
ENV LC_ALL ru_RU.UTF-8

RUN apt-get update && apt-get install -y \
    g++ \
    make \
    libpqxx-dev \
    libpq-dev \
    libboost-system-dev \
    libboost-date-time-dev \
    libssl-dev \
    wget \
    locales \
    && rm -rf /var/lib/apt/lists/*

# Генерируем локали для поддержки UTF-8 и русских символов
RUN locale-gen ru_RU.UTF-8

# Настраиваем локали
RUN update-locale LANG=ru_RU.UTF-8

WORKDIR /app

# Копируем файлы
COPY src/ ./src/
COPY html/ ./html/
COPY scripts/ ./scripts/
COPY Makefile .

# Собираем проект
RUN make

EXPOSE 8080

CMD ["./medical_server"]
