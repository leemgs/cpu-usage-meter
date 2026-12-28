
#-------------- Please specify the your compiler --------------
CC=gcc
#CC=/opt/arm-linux-uclibc/bin/arm-linux-uclibc-gcc

#-------------- Do not modify the below statements ------------
CFLAGS=-g -Wall

TARGET=cpumeter
OBJECTS=cpumeter.o

.PHONY: all clean test

all: $(TARGET)

clean:
	rm -f $(TARGET) $(OBJECTS) cpumeter-test

cpumeter: cpumeter.o
	$(CC) $(CFLAGS) -o $@ $<


.c.o:
	$(CC) $(CFLAGS) -c $<


test: cpumeter-test
	./cpumeter-test

cpumeter-test: tests/test_cpumeter.c cpumeter.c
	$(CC) $(CFLAGS) -o $@ tests/test_cpumeter.c
