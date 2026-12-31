CC ?= gcc
CXX ?= g++
CFLAGS ?= -std=c11 -Wall -Wextra -O2
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O2

all: billing_cli

gst_billing.o: gst_billing.c gst_billing.h
	$(CC) $(CFLAGS) -c gst_billing.c -o gst_billing.o

billing_cli: gst_billing.o billing_cli.cpp gst_billing.h
	$(CXX) $(CXXFLAGS) billing_cli.cpp gst_billing.o -o billing_cli

test: billing_cli
	./billing_cli --self-test

clean:
	rm -f gst_billing.o billing_cli billing_cli.exe
