#클로드의 도움을 받은 Makefile

CC = gcc
CFLAGS = -Wall -Wextra -g $(shell pkg-config --cflags gtk4)
LDLIBS = $(shell pkg-config --libs gtk4)

TARGET = app
SRCS = $(wildcard *.c)
OBJS = $(SRCS:.c=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all clean