# Makefile for HW2 - Dispatcher/Worker model with pthreads
CC = gcc
CFLAGS = -Wall -Wextra -Werror -pedantic -std=c99 -D_POSIX_C_SOURCE=200809L -g -pthread
LDFLAGS = -pthread
TARGET = hw2
OBJS = main.o util.o counters.o parse.o queue.o worker.o stats.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

%.o: %.c hw2.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all clean
