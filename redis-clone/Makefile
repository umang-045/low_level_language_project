CC      := gcc
CFLAGS  := -std=c11 -O2 -Wall -Wextra -Ihead
LDFLAGS := -pthread
SRCS    := main.c src/command.c src/registry.c src/store.c src/util.c src/resp.c src/tcp_server.c
OBJS    := $(SRCS:.c=.o)
TARGET  := mini_redis

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET) $(TARGET).exe

.PHONY: all clean
