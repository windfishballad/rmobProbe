CC ?= cc
AR ?= ar
CFLAGS ?= -O3 -Wall -Wextra -Wshadow
override CFLAGS += -std=gnu11 -fPIC -fvisibility=hidden
LIBS = -llzma -lpthread

all: rmobprobe librmobprobe.a librmobprobe.so

# Command line tool
rmobprobe: main.o librmobprobe.a
	$(CC) $(CFLAGS) $(LDFLAGS) $^ $(LIBS) -o $@

# Libraries
librmobprobe.a: rmobprobe.o
	$(AR) rcs $@ $^

librmobprobe.so: rmobprobe.o
	$(CC) $(CFLAGS) $(LDFLAGS) -shared $^ $(LIBS) -o $@

%.o: %.c rmobprobe.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f rmobprobe librmobprobe.a librmobprobe.so *.o

.PHONY: all clean
