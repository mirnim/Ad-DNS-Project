#클로드의 도움을 받은 Makefile

CC = gcc
CFLAGS = -Wall -Wextra -g -I. $(shell pkg-config --cflags gtk4)
LDLIBS = $(shell pkg-config --libs gtk4) -lws2_32

# gcc commands are hidden; only errors/warnings are printed.
# Run "mingw32-make V=1" to see the full commands again.
ifeq ($(V),1)
Q =
else
Q = @
endif

TARGET = app
SRCS = $(wildcard *.c) $(wildcard DNS/*.c) $(wildcard GUI/*.c) $(wildcard Core/*.c) $(wildcard List/*.c) $(wildcard Settings/*.c) $(wildcard Log/*.c)
OBJS = $(SRCS:.c=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(Q)$(CC) $(OBJS) -o $@ $(LDLIBS)

%.o: %.c
	$(Q)$(CC) $(CFLAGS) -c $< -o $@

clean:
	del /Q *.o DNS\*.o GUI\*.o Core\*.o List\*.o Settings\*.o Log\*.o app.exe app 2>nul

.PHONY: all clean