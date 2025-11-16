all: client server

client:
	gcc main_client.c -lpthread -o main_client

server:
	gcc main_server.c -lpthread -o main_server

clean:
	rm main_client main_server
