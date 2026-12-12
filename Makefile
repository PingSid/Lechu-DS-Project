CC = gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -pedantic -O2

ifeq ($(OS),Windows_NT)
TARGET := canteen.exe
RM_F := del /Q
else
TARGET := canteen
RM_F := rm -f
endif

SRC := main.c menu.c order_queue.c report.c
OBJ := $(SRC:.c=.o)
HDR := menu.h order_queue.h report.h

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) $(OBJ) -o $@

%.o: %.c $(HDR)
	$(CC) $(CFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

clean:
	-$(RM_F) $(TARGET) $(OBJ)

.PHONY: all run clean
