#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PORT_NUM 10000
#define USER_LIMIT 6

// escape codes for text colors
#define BLUE "\x1b[34;1m"
#define RED "\x1b[31;1m"
#define GREEN "\x1b[32;1m"
#define YELLOW "\x1b[33;1m"
#define MAGENTA "\x1b[35;1m"
#define CYAN "\x1b[36;1m"
#define DEFAULT "\x1b[0m"

char* COLORS[USER_LIMIT] = {BLUE, RED, YELLOW, GREEN, MAGENTA, CYAN};
int color_avail[6] = {0, 0, 0, 0, 0, 0};
int num_users = 0;

int active_rooms = 0;

typedef struct _user {
    int fd;
    int color_idx;
    char name[128];
    char* ip_addr;
    struct _user* next;
} user;

typedef struct _room {
    int id;
    user* users;
    struct _room* next;
} room;

// use linked list to track all current clients
user* head = NULL;
room* room_head = NULL;

void error(char* msg){
    perror(msg);
    exit(EXIT_FAILURE);
}

int create_room(){

    active_rooms++;

    room* new_room = malloc(sizeof(room));
    new_room->id = active_rooms;
    new_room->next = NULL;

    return active_rooms;

}

// executes the room exchange between client and server
int room_exchange(int* room_num, int client_fd){

    // receive message from client
    char buffer[128];
    memset(buffer, 0, 128);
    recv(client_fd, buffer, 128, 0);

    int num;
    int ret = sscanf(buffer, "%d\n", &num);

    // parse message

    // client requests new room
    if(num < 0){
        printf("client wants new room\n");
        // create new room + assign to room_num
        *(room_num) = create_room();
        printf("using %d\n", *room_num);

        memset(buffer, 0, 128);
        sprintf(buffer, "%d\n", *room_num);
        send(client_fd, buffer, 128, 0);

        return 1;
    } 

    // client gave room number    
    printf("client wants to be in room %d\n", num);
    // check if room exists
    if(num <= active_rooms && num > 0){
        *(room_num) = num;
        printf("using %d\n", *room_num);

        memset(buffer, 0, 128);
        sprintf(buffer, "%d\n", *room_num);
        send(client_fd, buffer, 128, 0);

        return 1;
    } else {
        close(client_fd);
        return 0;
    }
    
}

// executes the name exchange between client and server
void name_exchange(char name[128], int client_fd){

    // get name
    strcpy(name, "Please enter your name: ");
    send(client_fd, name, strlen(name), 0);

    memset(name, 0, 128);
    recv(client_fd, name, 128, 0);

    name[strlen(name) - 1] = 0;

}

// add new user to tail of linked list
void add_at_tail(user* new_user){

    if(head == NULL){
        head = new_user;
        return;
    }

    user* cur = head;
    while(cur->next != NULL){
        cur = cur->next;
    }

    cur->next = new_user;

}

// prints list of currently connected client
void print_clients(){

    if(head == NULL){
        printf("No clients currently connected.\n");
        return;
    }

    user* cur = head;

    printf("Currently connected: \n");

    while(cur != NULL){
        printf("%s (%s)\n", cur->name, cur->ip_addr);
        cur = cur->next;
    }

}

// uses fd to find correct user, copies name and color into provided buffers
void get_info(int fd, char* name, int* color_idx, char* ip_addr){

    if(head == NULL) error("Error: No clients connected.");

    user* cur = head;
    while(cur != NULL){
        if(fd == cur->fd){
            strcpy(name, cur->name);
            *color_idx = cur->color_idx;
            strcpy(ip_addr, cur->ip_addr);
        }
        cur = cur->next;
    }

}

// returns the index of first available color, marks it as taken
int get_available_color(){

    for(int i = 0; i < USER_LIMIT; i++){
        if(color_avail[i] == 0){
            color_avail[i] = 1;
            return i;
        }
    }

}

// send message to all users except for the original sender
void broadcast(int client_fd, char* message){

    if(head == NULL) error("Error: No users connected.");

    // get name & color of sender
    char name[128];
    int color_idx;
    char ip_addr[128];
    get_info(client_fd, name, &color_idx, ip_addr);

    char* color = COLORS[color_idx];

    // set up message
    char buffer[512];
    memset(buffer, 0, 512); 
    sprintf(buffer, "%s[%s (%s)] %s%s", color, name, ip_addr, message, DEFAULT);

    // traverse through all clients
    user* cur = head;

    while(cur != NULL){

        // only broadcast to clients that are not the sender
        if(client_fd != cur->fd){
            send(cur->fd, buffer, 512, 0);
        }

        cur = cur->next;
    }

}

// send message from server to all clients
void broadcast_all_clients(char* message){

    if(head == NULL) error("Error: No users connected.");

    // set up message
    char buffer[512];
    memset(buffer, 0, 512); 
    sprintf(buffer, "[Server] %s", message);

    // traverse through all clients
    user* cur = head;

    while(cur != NULL){
        send(cur->fd, buffer, 512, 0);
        cur = cur->next;
    }

}

// disconnects the client, removes from linked list and frees memory
void disconnect(int client_fd){

    user* client;

    if(head == NULL) return;

    // find & remove from linked list
    if(head->fd == client_fd){
        // head becomes client->next
        client = head;
        head = head->next;
    } else {
        // search for the node before disconnecting client
        user* cur = head;
        while(cur->next != NULL){
            if(cur->next->fd == client_fd){
                client = cur->next;
                cur->next = client->next;
                break;
            }
            cur = cur->next;
        }
    }

    if(client == NULL) error("Error: could not find disconnecting client.");

    num_users--;

    // send departure message
    char buffer[512];
    sprintf(buffer, "%s (%s) left the room!\n", client->name, client->ip_addr);
    if(num_users > 0) broadcast_all_clients(buffer);

    // print list of clients to server screen
    print_clients();

    // set color as available
    color_avail[client->color_idx] = 0;

    // free memory
    free(client->ip_addr);
    free(client);

}

// a thread to run this is created for every client that connects
// waits for messages from client, sends out to everyone else
void* thread_receive(void* param){

    int client_fd = *((int*) param);
    
    char buffer[512];
    int n;

    while(1){

        memset(buffer, 0, 512);
        n = recv(client_fd, buffer, 512, 0);

        // client disconnects
        if(n == 0 || (strcmp(buffer, "\n") == 0)){
            disconnect(client_fd);
            break;
        }

        broadcast(client_fd, buffer);

    }

    pthread_exit(EXIT_SUCCESS);

}

// creates a new user struct for client, adds them to linked list
void create_new_client(char name[128], int* client_fd, char* ip_addr){

    user* new_user = malloc(sizeof(user));
    
    new_user->fd = *client_fd;
    strcpy(new_user->name, name);

    // create new receive thread for client
    pthread_t receive_id;
    pthread_create(&receive_id, 0, thread_receive, (void*) client_fd);

    new_user->color_idx = get_available_color();

    new_user->ip_addr = malloc(strlen(ip_addr) + 1);
    strcpy(new_user->ip_addr, ip_addr);

    new_user->next = NULL;

    char buffer[512];
    sprintf(buffer, "%s (%s) joined the chat room!\n", name, ip_addr);
    if(num_users > 0) broadcast_all_clients(buffer);

    add_at_tail(new_user);
    num_users++;

}

// run by thread to constantly look for and accept new users
void* thread_accept(void* param){

    int server_fd = *((int*) param);

    while(1){

        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);

        int client_fd = accept(server_fd, 
                            (struct sockaddr*) &client_addr, 
                            &client_len);

        if(client_fd < 0) error("Error: accept() failed.");

        // room information
        int room_num;
        int ret = room_exchange(&room_num, client_fd);

        // if room exchange fails, jump to next iteration
        if(ret == 0) continue;

        // get name
        char name[128];
        name_exchange(name, client_fd);

        // create user pointer for new client and add to list
        create_new_client(name, &client_fd, inet_ntoa(client_addr.sin_addr));

        // print that they've joined
        printf("Connected to client: %s (%s)\n", name, inet_ntoa(client_addr.sin_addr));

        // print list of currently connected clients
        print_clients();

    }

    pthread_exit(EXIT_SUCCESS);

}

int main(int argc, char** argv){

    // create socket
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if(server_fd < 0) error("Error: socket() failed.");

    // set up & bind socket
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT_NUM);
    server_addr.sin_addr.s_addr = INADDR_ANY;

    int ret_bind = bind(server_fd, (struct sockaddr*) &server_addr, sizeof(server_addr));
    if(ret_bind == -1) error("Error: bind() failed.");

    // start listening
    int ret_listen = listen(server_fd, USER_LIMIT);
    if(ret_listen == -1) error("Error: listen() failed.");

    // start running accept thread
    pthread_t accept_id;
    pthread_create(&accept_id, 0, thread_accept, (void*) &server_fd);

    pthread_join(accept_id, NULL);

    // close server
    close(server_fd);

}
