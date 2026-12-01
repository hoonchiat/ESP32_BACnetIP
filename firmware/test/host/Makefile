# Host-side unit tests for the pure BACnet core — no ESP-IDF required.
#   make        # build + run all suites
#   make clean

CC      ?= cc
CFLAGS  ?= -std=c11 -Wall -Wextra -O2
LDLIBS  ?= -lm

BAC      := ../../components/bacnet
BAC_INC  := -I$(BAC)/include

.PHONY: all test clean
all: test

test: test_bacnet_tag test_bacnet_bvlc test_bacnet_npdu test_bacnet_apdu test_bacnet_objects test_bacnet_devmgmt
	@echo "=== bacnet_tag ===";     ./test_bacnet_tag
	@echo "=== bacnet_bvlc ===";    ./test_bacnet_bvlc
	@echo "=== bacnet_npdu ===";    ./test_bacnet_npdu
	@echo "=== bacnet_apdu ===";    ./test_bacnet_apdu
	@echo "=== bacnet_objects ==="; ./test_bacnet_objects
	@echo "=== bacnet_devmgmt ==="; ./test_bacnet_devmgmt

test_bacnet_tag: test_bacnet_tag.c $(BAC)/bacnet_tag.c
	$(CC) $(CFLAGS) $(BAC_INC) $^ -o $@ $(LDLIBS)

test_bacnet_bvlc: test_bacnet_bvlc.c $(BAC)/bacnet_bvlc.c
	$(CC) $(CFLAGS) $(BAC_INC) $^ -o $@ $(LDLIBS)

test_bacnet_npdu: test_bacnet_npdu.c $(BAC)/bacnet_npdu.c
	$(CC) $(CFLAGS) $(BAC_INC) $^ -o $@ $(LDLIBS)

test_bacnet_apdu: test_bacnet_apdu.c $(BAC)/bacnet_apdu.c $(BAC)/bacnet_tag.c
	$(CC) $(CFLAGS) $(BAC_INC) $^ -o $@ $(LDLIBS)

test_bacnet_objects: test_bacnet_objects.c $(BAC)/bacnet_objects.c $(BAC)/bacnet_apdu.c $(BAC)/bacnet_tag.c
	$(CC) $(CFLAGS) $(BAC_INC) $^ -o $@ $(LDLIBS)

test_bacnet_devmgmt: test_bacnet_devmgmt.c $(BAC)/bacnet_objects.c $(BAC)/bacnet_apdu.c $(BAC)/bacnet_tag.c
	$(CC) $(CFLAGS) $(BAC_INC) $^ -o $@ $(LDLIBS)

clean:
	rm -f test_bacnet_tag test_bacnet_bvlc test_bacnet_npdu test_bacnet_apdu test_bacnet_objects test_bacnet_devmgmt
