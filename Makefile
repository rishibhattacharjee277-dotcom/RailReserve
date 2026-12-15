CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra

ifeq ($(OS),Windows_NT)
  LDFLAGS = -lws2_32
  SERVER_BIN = RailReserve.exe
  CLI_BIN = RailReserveCLI.exe
else
  LDFLAGS =
  SERVER_BIN = RailReserve
  CLI_BIN = RailReserveCLI
endif

all: server cli

server: backend/server.c backend/dsa.c backend/dsa.h
	$(CC) $(CFLAGS) backend/server.c backend/dsa.c -o $(SERVER_BIN) $(LDFLAGS)

cli: backend/cli.c backend/dsa.c backend/dsa.h
	$(CC) $(CFLAGS) backend/cli.c backend/dsa.c -o $(CLI_BIN)

clean:
	rm -f RailReserve RailReserve.exe RailReserveCLI RailReserveCLI.exe
