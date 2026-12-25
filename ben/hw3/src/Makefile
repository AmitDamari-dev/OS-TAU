# Makefile for homework 3: chat server and client

CC = gcc
CFLAGS = -Wall -Wextra -Werror -pedantic -std=c99 -D_POSIX_C_SOURCE=200809L -g

all: hw3server hw3client

hw3server: hw3server.o common.o
	$(CC) $(CFLAGS) -o $@ $^

hw3client: hw3client.o common.o
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c common.h
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f hw3server hw3client *.o

.PHONY: all clean
