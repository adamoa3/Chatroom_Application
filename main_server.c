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
#define ROOM_LIMIT 10

// escape codes for text colors
#define BLUE "\x1b[34;1m"
#define RED "\x1b[31;1m"
#define GREEN "\x1b[32;1m"
#define YELLOW "\x1b[33;1m"
#define MAGENTA "\x1b[35;1m"
#define CYAN "\x1b[36;1m"
#define DEFAULT "\x1b[0m"

char* COLORS[USER_LIMIT] = {BLUE, RED, YELLOW, GREEN, MAGENTA, CYAN};

// each user holds a pointer to next user in room linked list
typedef struct _user {
    int fd;
    int color_idx;
    char name[128];
    char* ip_addr;
    struct _user* next;
} user;

// each room holds an int user count and a linked list of all users
typedef struct _room {
    int active;
    int user_count;
    int color_avail[USER_LIMIT];
    user* users;
} room;

struct thread_args {
    int fd;
    int room_num;
};

// use array to track rooms
room rooms[ROOM_LIMIT];
int active_rooms = 0;

void error(char* msg){
    perror(msg);
    exit(EXIT_FAILURE);
}

// initializes all rooms in room array
// all rooms start "inactive", are activared when a client uses "new"
void initialize_rooms(){
    for(int i = 0; i < ROOM_LIMIT; i++){
        rooms[i].active = 0;
        rooms[i].user_count = 0;
        rooms[i].users = NULL;

        for(int j = 0; j < USER_LIMIT; j++){
            rooms[i].color_avail[j] = 0;
        }
    }
}

// prints the users for a given room
void print_room(int room_num){

    user* cur = rooms[room_num].users;
    while(cur != NULL){
        printf("\t%s (%s)\n", cur->name, cur->ip_addr);
        cur = cur->next;
    }

}

// prints all current active rooms and its users
void print_active_rooms(){
    for(int i = 0; i < ROOM_LIMIT; i++){
        if(rooms[i].active){
            printf("Room %d: %d people\n", i + 1, rooms[i].user_count);
            print_room(i);
        }
    }
}

// activates a new room and returns its number
int activate_new_room(){
    int idx = active_rooms;
    rooms[idx].active = 1;
    active_rooms++;
    return idx;
}

// sends the room info to the client if they don't make a choice
int send_info(int client_fd){

    char buffer[256];
    memset(buffer, 0, 256);

    for(int i = 0; i < ROOM_LIMIT; i++){

        if(active_rooms == 0){
            sprintf(buffer, "\tNo rooms are currently active.\n");
            send(client_fd, buffer, strlen(buffer), 0);
            memset(buffer, 0, 256);
            break;
        }

        if(rooms[i].active){

            char* mult;
            if(rooms[i].user_count == 1){
                mult = "person";
            } else {
                mult = "people";
            }

            sprintf(buffer, "\tRoom %d: %d %s\n", i + 1, rooms[i].user_count, mult);
            send(client_fd, buffer, strlen(buffer), 0);
            memset(buffer, 0, sizeof(buffer));

        }

    }

    sprintf(buffer, "Choose the room number or type [new] to create a new room: ");
    send(client_fd, buffer, strlen(buffer), 0);

    // wait for response
    int val;
    memset(buffer, 0, sizeof(buffer));
    recv(client_fd, buffer, sizeof(buffer), 0);
    sscanf(buffer, "%d\n", &val);
    
    return val;
    
}

// executes the room exchange between client and server
int room_exchange(int* room_num, int client_fd){

    int num;

    // receive message from client
    char buffer[128];
    memset(buffer, 0, 128);
    recv(client_fd, buffer, 128, 0);

    if(strcmp(buffer, "info") == 0){
        num = send_info(client_fd);
        printf("num is %d\n", num);
    } else {
        int ret = sscanf(buffer, "%d\n", &num);
    }

    // parse message

    // client requests new room
    if(num < 0){
        // create new room + assign to room_num
        *(room_num) = activate_new_room();

        memset(buffer, 0, 128);
        sprintf(buffer, "%d\n", *room_num);
        send(client_fd, buffer, strlen(buffer), 0);

        return 1;
    } 

    // client gave room number    
    // convert num to index
    num = num - 1;

    // check if room exists and isn't at capacity
    if(num < active_rooms && rooms[num].user_count < USER_LIMIT){
        *(room_num) = num;

        memset(buffer, 0, 128);
        sprintf(buffer, "%d\n", *room_num);
        send(client_fd, buffer, strlen(buffer), 0);

        return 1;
    } else {
        close(client_fd);
        return 0;
    }
    
}

// executes the name exchange between client and server
void name_exchange(char name[128], int client_fd){

    // send protocol message
    /*
    send(client_fd, "ENTER_NAME\n", 11, 0);
    memset(name, 0, 128);
    recv(client_fd, name, 128, 0);
    printf("name is: %s\n", name);
    name[strlen(name) - 1] = 0;
    */


    send(client_fd, "ENTER_NAME\n", strlen("ENTER_NAME\n"), 0);

    printf("SERVER: waiting for name...\n");

    int n = recv(client_fd, name, 128, 0);
    if (n <= 0) return; // client disconnected

    if(name[n-1] == '\n') name[n - 1] = 0;

    printf("name is: %s\n", name);


}

// gets info from a certain client given its file descriptor and room number
void get_info_room(int room_num, int fd, char* name, char* ip_addr, int* color_idx){

    user* cur = rooms[room_num].users;
    while(cur != NULL){
        if(fd == cur->fd){
            strcpy(name, cur->name);
            *color_idx = cur->color_idx;
            strcpy(ip_addr, cur->ip_addr);
            break;
        }
        cur = cur->next;
    }

}

// fetches the index of the next available color in the given room
int get_color_room(int room_num){
    for(int i = 0; i < USER_LIMIT; i++){
        if(rooms[room_num].color_avail[i] == 0){
            rooms[room_num].color_avail[i] = 1;
            return i;
        }
    }
}

// send message to all users in room except original sender
void broadcast_to_room(int client_fd, char* message, int room_num){

    int color_idx;
    char name[128];
    char ip_addr[128];
    get_info_room(room_num, client_fd, name, ip_addr, &color_idx);

    char* color = COLORS[color_idx];

    // set up message
    char buffer[512];
    memset(buffer, 0, 512); 
    sprintf(buffer, "%s[%s (%s)] %s%s", color, name, ip_addr, message, DEFAULT);

    // traverse through all clients
    user* cur = rooms[room_num].users;

    while(cur != NULL){

        // only broadcast to clients that are not the sender
        if(client_fd != cur->fd){
            send(cur->fd, buffer, strlen(buffer), 0);
        }

        cur = cur->next;
    }


}

// send message from server to all clients in room
void server_to_room(char* message, int room_num){

    // set up message
    char buffer[512];
    memset(buffer, 0, 512); 
    sprintf(buffer, "[Server] %s", message);

    // traverse through all clients
    user* cur = rooms[room_num].users;

    while(cur != NULL){
        send(cur->fd, buffer, strlen(buffer), 0);
        cur = cur->next;
    }

}

// removes a client from a room, called when client disconnects
void remove_from_room(int client_fd, int room_num){

    user* client;

    if(rooms[room_num].users == NULL) return;

    // find & remove from linked list
    if(rooms[room_num].users->fd == client_fd){
        // head becomes client->next
        client = rooms[room_num].users;
        rooms[room_num].users = rooms[room_num].users->next;
    } else {
        // search for the node before disconnecting client
        user* cur = rooms[room_num].users;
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

    rooms[room_num].user_count--;

    // send departure message
    char buffer[512];
    sprintf(buffer, "%s (%s) left the room!\n", client->name, client->ip_addr);
    if(rooms[room_num].user_count > 0) server_to_room(buffer, room_num);

    // set color as available
    rooms[room_num].color_avail[client->color_idx] = 0;

    // print remaining users on screen
    printf("Disconnected from client: %s (%s)\n", client->name, client->ip_addr);
    print_active_rooms();

    // free memory
    free(client->ip_addr);
    free(client);

}

// a thread to run this is created for every client that connects
// waits for messages from client, sends out to everyone else
void* thread_receive(void* param){

    struct thread_args* args = (struct thread_args*) param;
    int client_fd = args->fd;
    int room_num = args->room_num;
    free(args);
    
    char buffer[512];
    int n;

    while(1){

        memset(buffer, 0, 512);
        n = recv(client_fd, buffer, 512, 0);

        // client disconnects
        if(n == 0 || (strcmp(buffer, "\n") == 0)){
            remove_from_room(client_fd, room_num);
            break;
        }

        broadcast_to_room(client_fd, buffer, room_num);

    }

    pthread_exit(EXIT_SUCCESS);

}

// adds a new user to a room, called during create_new_client
void add_to_room(user* new_user, int room_num){
    
    // increase user count
    rooms[room_num].user_count++;

    // add user to linked list
    if(rooms[room_num].users == NULL){
        rooms[room_num].users = new_user;
    } else {
        // loop through to the end and add it
        user* cur = rooms[room_num].users;
        while(cur->next != NULL){
            cur = cur->next;
        }
        cur->next = new_user;
    }

}

// creates a new user struct for client, adds them to linked list, called during thread_accept
void create_new_client(char name[128], int* client_fd, char* ip_addr, int room_num){

    user* new_user = malloc(sizeof(user));
    
    new_user->fd = *client_fd;
    strcpy(new_user->name, name);

    // create new receive thread for client
    pthread_t receive_id;
    struct thread_args* args = malloc(sizeof(struct thread_args));
    args->fd = *client_fd;
    args->room_num = room_num;
    pthread_create(&receive_id, 0, thread_receive, (void*) args);

    //new_user->color_idx = get_available_color();
    new_user->color_idx = get_color_room(room_num);

    new_user->ip_addr = malloc(strlen(ip_addr) + 1);
    strcpy(new_user->ip_addr, ip_addr);

    new_user->next = NULL;

    add_to_room(new_user, room_num);

    char buffer[512];
    sprintf(buffer, "%s (%s) joined the chat room!\n", name, ip_addr);
    if(rooms[room_num].user_count > 0) server_to_room(buffer, room_num);

}

// run by thread to constantly look for and accept new users
void* thread_accept(void* param){

    struct thread_args* args = (struct thread_args*) param;
    int server_fd =args->fd;
    free(args);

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
        create_new_client(name, &client_fd, inet_ntoa(client_addr.sin_addr), room_num);

        // print that they've joined
        printf("Connected to client: %s (%s)\n", name, inet_ntoa(client_addr.sin_addr));

        // print list of currently connected clients
        print_active_rooms();

    }

    pthread_exit(EXIT_SUCCESS);

}

// sets up socket, starts running neccessary threads
int main(int argc, char** argv){

    initialize_rooms();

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
    struct thread_args* args = malloc(sizeof(struct thread_args));
    args->fd = server_fd;
    pthread_create(&accept_id, 0, thread_accept, (void*) args);

    pthread_join(accept_id, NULL);

    // close server
    close(server_fd);

}
