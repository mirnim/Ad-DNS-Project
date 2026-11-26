#클로드의 도움을 받은 Makefile

CC = gcc
CFLAGS = -Wall -Wextra -g -I. $(shell pkg-config --cflags gtk4)
LDLIBS = $(shell pkg-config --libs gtk4) -lws2_32 -lshell32 -lole32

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
DEPS = $(OBJS:.o=.d)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(Q)$(CC) $(OBJS) -o $@ $(LDLIBS)

# -MMD -MP: gcc also writes a .d file listing every header the .c includes,
# so changing a header (e.g. a struct in Core/types.h) rebuilds every file
# that uses it. Without this, old .o files keep the old struct layout and
# the program can crash in strange places.
%.o: %.c
	$(Q)$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

-include $(DEPS)

clean:
	del /Q *.o DNS\*.o GUI\*.o Core\*.o List\*.o Settings\*.o Log\*.o *.d DNS\*.d GUI\*.d Core\*.d List\*.d Settings\*.d Log\*.d app.exe app 2>nul

.PHONY: all clean