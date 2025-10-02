#include <stdio.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <cstdlib>
#include <unistd.h>
#include <cstring>
#include <vector>
#include <poll.h>
#include <signal.h>
#include <algorithm>

typedef struct pollfd pollfd;

#define STDIN 0
#define STDOUT 1
#define BUFFER_SIZE 1024

const char *BROADCAST_IP = "192.168.1.255";
const char *SELECT_ROOM = "Select a room: ";
const char *FULL_ROOM = "The room is full!\n";
const char *TIME_UP = "Your time is up!\n";
const char *NOT_CHOOSE = "not chose";

enum SockKind
{
    Nothing,
    Connecting,
    Binding
};

enum State
{
    START,
    NAME,
    ROOM_LIST,
    ROOM_NUM,
    ROOM_PORT,
    START_GAME,
    CHOOSING,
    TIMEOUT,
    RESULT,
    END_MATCH
};

State state = START;
char buffer[BUFFER_SIZE];

void alarm_handler(int sig)
{
    write(STDOUT, TIME_UP, strlen(TIME_UP));
    state = TIMEOUT;
}

int make_socket(int type, const char *ipaddr, uint16_t port, SockKind sock_kind = Nothing)
{
    struct sockaddr_in socket_addr;
    int socket_fd, opt = 1;

    socket_addr.sin_family = AF_INET;
    if (inet_pton(AF_INET, ipaddr, &(socket_addr.sin_addr)) == -1)
        perror("FAILED: Input ipv4 address invalid");

    if ((socket_fd = socket(AF_INET, type, 0)) == -1)
        perror("FAILED: Socket was not created");

    if (sock_kind == Binding)
    {
        int broadcast = 1;
        if (setsockopt(socket_fd, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast)) == -1)
            perror("FAILED: Making socket broadcastable failed");
    }

    if (setsockopt(socket_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1)
        perror("FAILED: Making socket reusable failed");

    if (setsockopt(socket_fd, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt)) == -1)
        perror("FAILED: Making socket reusable port failed");

    memset(socket_addr.sin_zero, 0, sizeof(socket_addr.sin_zero));

    socket_addr.sin_port = htons(port);

    switch (sock_kind)
    {
    case Connecting:
        if (connect(socket_fd, (sockaddr *)(&socket_addr), sizeof(socket_addr)))
            perror("FAILED: Connect");
        break;

    case Binding:
        if (bind(socket_fd, (const struct sockaddr *)(&socket_addr), sizeof(socket_addr)) == -1)
            perror("FAILED: Bind unsuccessfull");
        break;

    default:
        break;
    }

    return socket_fd;
}

template <typename Socket>
typename std::vector<Socket>::iterator find_fd(std::vector<Socket> &sockets, int fd)
{
    return std::find_if(sockets.begin(), sockets.end(),
                        [fd](const Socket &socket)
                        { return socket.fd == fd; });
}

void recv_write(int fd)
{
    memset(buffer, 0, BUFFER_SIZE);
    recv(fd, buffer, BUFFER_SIZE, 0);
    write(STDOUT, buffer, strlen(buffer));
}

void read_send(int fd)
{
    memset(buffer, 0, BUFFER_SIZE);
    read(STDIN, buffer, BUFFER_SIZE);
    buffer[strlen(buffer) - 1] = 0; // remove '\n' character
    send(fd, buffer, strlen(buffer), 0);
}

int main(int argc, char *argv[])
{
    if (argc != 3)
        perror("Invalid Arguments");

    char *ipaddr = argv[1];
    uint16_t port = strtol(argv[2], NULL, 10);

    std::vector<pollfd> pfds;
    pfds.push_back(pollfd{STDIN, POLLIN, 0});

    signal(SIGALRM, alarm_handler);
    siginterrupt(SIGALRM, 0);

    int server_fd = make_socket(SOCK_STREAM, ipaddr, port, Connecting);
    int server_bcfd = make_socket(SOCK_DGRAM, BROADCAST_IP, port + 1, Binding);

    pfds.push_back(pollfd{server_fd, POLLIN, 0});
    pfds.push_back(pollfd{server_bcfd, POLLIN, 0});

    int room_fd, room_bcfd;
    uint16_t room_port;

    while (true)
    {
        poll(pfds.data(), (nfds_t)(pfds.size()), -1);

        if (find_fd(pfds, server_bcfd)->revents & POLLIN) // end game
        {
            recv_write(server_bcfd);
            break;
        }

        switch (state)
        {
        case START: // show name question
            recv_write(server_fd);
            state = NAME;
            break;

        case NAME: // get name
            read_send(server_fd);
            state = ROOM_LIST;
            break;

        case ROOM_LIST: // show availble rooms list
            recv_write(server_fd);
            write(STDOUT, SELECT_ROOM, strlen(SELECT_ROOM));
            state = ROOM_NUM;
            break;

        case ROOM_NUM: // get room number
            read_send(server_fd);
            state = ROOM_PORT;
            break;

        case ROOM_PORT: // receive port
            memset(buffer, 0, BUFFER_SIZE);
            recv(server_fd, buffer, BUFFER_SIZE, 0);
            room_port = strtol(buffer, NULL, 10);
            room_fd = make_socket(SOCK_STREAM, ipaddr, room_port, Connecting);
            room_bcfd = make_socket(SOCK_DGRAM, BROADCAST_IP, room_port + 1, Binding);
            pfds.push_back(pollfd{room_fd, POLLIN, 0});
            pfds.push_back(pollfd{room_bcfd, POLLIN, 0});
            state = START_GAME;
            break;

        case START_GAME: // show choices
            recv_write(room_fd);
            if (strcmp(buffer, FULL_ROOM) == 0)
                state = END_MATCH;
            else
            {
                state = CHOOSING;
                alarm(10);
            }
            break;

        case CHOOSING: // get choice
            alarm(0);
            read_send(room_fd);
            state = RESULT;
            break;

        case TIMEOUT:
            send(room_fd, NOT_CHOOSE, strlen(NOT_CHOOSE), 0);
            state = RESULT;
            break;

        case RESULT: // show result
            recv_write(room_bcfd);
            state = END_MATCH;
            break;

        case END_MATCH:
            close(room_fd);
            close(room_bcfd);
            pfds.erase(find_fd(pfds, room_fd));
            pfds.erase(find_fd(pfds, room_bcfd));
            state = ROOM_LIST;
            break;

        default:
            break;
        }
    }

    close(server_fd);
}