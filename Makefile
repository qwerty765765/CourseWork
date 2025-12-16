CC = g++
CFLAGS = -std=c++17 -pthread -Wall -Wextra -Wno-unused-result -O2 -I./src -D_GLIBCXX_USE_CXX11_ABI=1
LIBS = -lpqxx -lpq -lboost_system -lssl -lcrypto -lpthread
TARGET = medical_server

SRC_DIR = src
OBJ_DIR = obj

SOURCES = $(SRC_DIR)/main.cpp \
          $(SRC_DIR)/server/server.cpp \
          $(SRC_DIR)/server/routes.cpp \
          $(SRC_DIR)/database/database.cpp \
          $(SRC_DIR)/auth/auth.cpp \
          $(SRC_DIR)/models/user.cpp \
          $(SRC_DIR)/models/patient.cpp \
          $(SRC_DIR)/utils/security.cpp

OBJECTS = $(SOURCES:$(SRC_DIR)/%.cpp=$(OBJ_DIR)/%.o)

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(CFLAGS) -o $@ $^ $(LIBS)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(OBJ_DIR) $(TARGET)

docker-build:
	docker-compose build

docker-up:
	docker-compose up -d

docker-down:
	docker-compose down

docker-logs:
	docker-compose logs -f

docker-rebuild:
	docker-compose down
	docker-compose build --no-cache
	docker-compose up -d

.PHONY: all clean docker-build docker-up docker-down docker-logs docker-rebuild
