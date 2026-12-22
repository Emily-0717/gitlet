CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -g
TARGET = gitlet
OBJS = gitlet_main.o gitlet.o

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS)

%.o: %.c gitlet.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: clean
