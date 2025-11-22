#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <ctype.h>

#define PORT_NUM 10000

void error(char* msg){
    perror(msg);
    exit(EXIT_FAILURE);
}

int room_exchange(int server_fd, int flag){

    char buffer[128];
    memset(buffer, 0, 128);

    sprintf(buffer, "%d\n", flag);
    send(server_fd, buffer, strlen(buffer), 0);

    memset(buffer, 0, 128);
    if(recv(server_fd, buffer, 128, 0) == 0){
        printf("The given room number does not exist on the server, or the room is full.\n");
        exit(EXIT_FAILURE);
    }

    int num;
    sscanf(buffer, "%d\n", &num);
    return num;

}

int name_exchange(int server_fd){

    /*
    char name[128];
    int n;

    // get name message
    do {
        memset(name, 0, 128);
        recv(server_fd, name, 128, 0);
    } while (strcmp(name, "ENTER_NAME\n") != 0);
    
    printf("Please enter your name: ");
    fflush(stdout);

    if(n < 0) error("Eror: recv() failed.\n");

    // send name
    memset(name, 0, 128);
    fgets(name, 128, stdin);
    send(server_fd, name, strlen(name), 0);

    */

    char buf[128];
    int n;

    // wait for ENTER_NAME
    /*
    printf("CLIENT: waiting for ENTER_NAME...\n");
    while (1) {
        n = recv(server_fd, buf, sizeof(buf) - 1, 0);
        printf("DEBUG: recv returned %d bytes\n", n);
        if (n <= 0) return -1; // server closed or error

        buf[n] = 0; // null-terminate

        if (strstr(buf, "ENTER_NAME") != NULL)
            break;
    }
            */

    printf("Please enter your name: ");
    fflush(stdout);

    fgets(buf, sizeof(buf), stdin);

    send(server_fd, buf, strlen(buf), 0);

    return 0;

}

int info_exchange(int server_fd){

    char buffer[256];
    memset(buffer, 0, 256);

    sprintf(buffer, "info");
    send(server_fd, buffer, strlen(buffer), 0);
    memset(buffer, 0, sizeof(buffer));

    printf("Server says following options are available:\n");
    while(1){

        recv(server_fd, buffer, sizeof(buffer), 0);
        printf("%s", buffer);
        fflush(stdout);

        // break loop if ending message received
        if(strstr(buffer, "Choose the room number or type [new] to create a new room: ") != NULL){
            memset(buffer, 0, sizeof(buffer));
            break;
        }

        memset(buffer, 0, sizeof(buffer));

    }

    fgets(buffer, sizeof(buffer), stdin);

    int num;
    if(strcmp(buffer, "new\n") == 0){
        // send negative value to tell server to make new room
        num = -1;
    } else if(isdigit(buffer[0])) {
        // send user value
        sscanf(buffer, "%d\n", &num);
    } else {
        // user input is invalid
        printf("Invalid input.\n");
        return info_exchange(server_fd);
    }

    memset(buffer, 0, sizeof(buffer));
    sprintf(buffer, "%d\n", num);
    send(server_fd, buffer, strlen(buffer), 0);

    memset(buffer, 0, 128);
    if(recv(server_fd, buffer, 128, 0) == 0){
        printf("The given room number does not exist on the server, or the room is full.\n");
        exit(EXIT_FAILURE);
    }

    int room;
    sscanf(buffer, "%d\n", &room);
    return room;
    
}

// reads in any messages from server and prints
void* thread_read(void* param){

    int server_fd = *((int*) param);

    char buffer[512];
    int n;

    // enter main loop
    while(1){

        memset(buffer, 0, 512);
        n = recv(server_fd, buffer, 512, 0);

        if(n == -1) error("Error: recv() failed.");

        if(n == 0) break;

        printf("\n%s\n", buffer);
        
    }

    pthread_exit(EXIT_SUCCESS);

}

// sends in any messages from client to server
void* thread_write(void* param){

    int server_fd = *((int*) param);

    char buffer[512];
    int n;

    while(1){

        memset(buffer, 0, 512);
        fgets(buffer, 512, stdin);
        n = send(server_fd, buffer, strlen(buffer), 0);

        if(n == -1) error("Error: send() failed.");

        if(strcmp(buffer, "\n") == 0){
            printf("Attempting to disconnect...\n");
            // shutdown the connection
            shutdown(server_fd, SHUT_RDWR);
            break;
        }
        
    }

    pthread_exit(EXIT_SUCCESS);

}

void connect_to_server(int* server_fd, char* ip_addr){

    // set up socket
    *server_fd = socket(AF_INET, SOCK_STREAM, 0);

    struct sockaddr_in server_addr;
	memset((char*) &server_addr, 0, sizeof(server_addr));

	server_addr.sin_family = AF_INET;
	server_addr.sin_addr.s_addr = inet_addr(ip_addr);
	server_addr.sin_port = htons(PORT_NUM);

    // connect to server
	printf("Try connecting to %s...\n", inet_ntoa(server_addr.sin_addr));

    int status = connect(*server_fd, (struct sockaddr*) &server_addr, sizeof(server_addr));
    if(status == -1) error("Error: connect() failed.");

}

int main(int argc, char** argv){

    // check user input
    if (argc < 2) error("Error: Please enter server IP address.");
    //if (argc != 3) error("Error: Please provide both server IP address and room information.");

    // attempt connecting to server
    int server_fd;
    connect_to_server(&server_fd, argv[1]);

    // room information
    
    if(argc == 3){
        int flag = 0;
        if(strcmp("new", argv[2]) == 0){
            flag = -1;
        } else {
            flag = atoi(argv[2]);
        }
        int room = room_exchange(server_fd, flag) + 1;
        printf("Connected to %s with room number %d\n", argv[1], room);
        
    } else {
        // recieve room description from server
        int room = info_exchange(server_fd) + 1;
        printf("Connected to %s with room number %d\n", argv[1], room);
    }
    
    // give name to server
    name_exchange(server_fd);

    printf("name exchange complete\n");

    // create threads
    pthread_t read_id;
    pthread_create(&read_id, 0, thread_read, (void *) &server_fd);

    pthread_t write_id;
    pthread_create(&write_id, 0, thread_write, (void*) &server_fd);

    // wait for threads
    pthread_join(read_id, NULL);
    pthread_join(write_id, NULL);

    exit(EXIT_SUCCESS);

}
