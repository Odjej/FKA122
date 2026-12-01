CC = gcc
CFLAGS = -Wall -Wextra -I../include
LDLIBS = -lgsl -lgslcblas -lm

SOURCES = main.c run.c tools.c

.PHONY: all clean

all: run

run: $(SOURCES)
	$(CC) $(CFLAGS) $(SOURCES) $(LDLIBS) -o $@

clean:
	$(RM) run
