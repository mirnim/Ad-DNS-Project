#클로드의 도움을 받은 Makefile

CC = gcc
CFLAGS = -Wall -Wextra -g -I. $(shell pkg-config --cflags gtk4)
LDLIBS = $(shell pkg-config --libs gtk4) -lws2_32

TARGET = app
SRCS = $(wildcard *.c) $(wildcard DNS/*.c) $(wildcard GUI/*.c)
OBJS = $(SRCS:.c=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $@ $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) app.exe app

.PHONY: all clean