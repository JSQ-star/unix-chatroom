CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -g -D_GNU_SOURCE -pthread
LDFLAGS = -pthread

SERVER = chat_server
CLIENT = chat_client

SERVER_SRC = src/main.c src/server.c src/chat.c src/connpool.c src/threadpool.c src/util.c
CLIENT_SRC = src/client.c src/util.c

all: $(SERVER) $(CLIENT)

$(SERVER): $(SERVER_SRC)
	$(CC) $(CFLAGS) -o $@ $(SERVER_SRC) $(LDFLAGS)

$(CLIENT): $(CLIENT_SRC)
	$(CC) $(CFLAGS) -o $@ $(CLIENT_SRC) $(LDFLAGS)

clean:
	rm -f $(SERVER) $(CLIENT)

.PHONY: all clean
