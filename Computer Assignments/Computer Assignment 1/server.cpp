#include <stdio.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <poll.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include <map>
#include <utility>

typedef struct pollfd pollfd;

#define STDIN 0
#define STDOUT 1
#define BUFFER_SIZE 1024
#define NUM_PLAYERS 2
#define INVALID_FD 0

const char *BROADCAST_IP = "192.168.1.255";
const char *SERVER_LAUNCHED = "Server Launched!\n";
const char *NEW_CLIENT = "New Client Connection!\n";
const char *NEW_PLAYER = "New Player Connection!\n";
const char *ASK_NAME = "Name: ";
const char *FULL_ROOM = "The room is full!\n";
const char *CHOICES = "Choose (rock, paper, scissors): ";
const char *WON_MSG = "You won the game!\n";
const char *NOT_WON_MSG = "You didn't win the game!\n";
const char *ENTER_ROOM = "You entered the room!\n";
const char *NO_WINNER = "No Winner";
const char *NOT_CHOOSE = "not chose";

int make_socket(int type, bool broadcasting = false)
{
    int socket_fd, opt = 1;

    if ((socket_fd = socket(AF_INET, type, 0)) == -1)
        perror("FAILED: Socket was not created");

    if (broadcasting)
    {
        int broadcast = 1;
        if (setsockopt(socket_fd, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast)) == -1)
            perror("FAILED: Making socket broadcastable failed");
    }

    if (setsockopt(socket_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1)
        perror("FAILED: Making socket reusable failed");

    if (setsockopt(socket_fd, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt)) == -1)
        perror("FAILED: Making socket reusable port failed");

    return socket_fd;
}

struct sockaddr_in make_addr(int socket_fd, const char *ipaddr, uint16_t port, bool listening = false)
{
    struct sockaddr_in socket_addr;

    socket_addr.sin_family = AF_INET;
    if (inet_pton(AF_INET, ipaddr, &(socket_addr.sin_addr)) == -1)
        perror("FAILED: Input ipv4 address invalid");

    memset(socket_addr.sin_zero, 0, sizeof(socket_addr.sin_zero));

    socket_addr.sin_port = htons(port);

    if (bind(socket_fd, (const struct sockaddr *)(&socket_addr), sizeof(socket_addr)) == -1)
        perror("FAILED: Bind unsuccessfull");

    if (listening)
        if (listen(socket_fd, 20) == -1)
            perror("FAILED: Listen unsuccessfull");

    return socket_addr;
}

std::pair<uint16_t, uint16_t> get_room_ports(uint16_t server_port, int nroom)
{
    uint16_t uc_port = server_port + 2 * nroom;
    uint16_t bc_port = server_port + 2 * nroom + 1;
    return std::make_pair(uc_port, bc_port);
}

template <typename Socket>
typename std::vector<Socket>::iterator find_fd(std::vector<Socket> &sockets, int fd)
{
    return std::find_if(sockets.begin(), sockets.end(),
                        [fd](const Socket &socket)
                        { return socket.fd == fd; });
}

class Server
{
public:
    int fd;

    Server(char *ipaddr, uint16_t uc_port, uint16_t bc_port)
        : fd(make_socket(SOCK_STREAM)),
          bcfd(make_socket(SOCK_DGRAM, true)),
          bcaddr(make_addr(bcfd, BROADCAST_IP, bc_port))
    {
        make_addr(fd, ipaddr, uc_port, true);
    }

    bool is_registered(int client_fd)
    {
        return find_fd(clients, client_fd) != clients.end();
    }

    void register_client(std::string client_name, int client_fd)
    {
        clients.push_back(Client{client_name, client_fd});
    }

    std::string get_client_name(int client_fd)
    {
        return find_fd(clients, client_fd)->name;
    }

    void remove_client(int fd)
    {
        clients.erase(find_fd(clients, fd));
    }

    void increase_score(std::string winner_name)
    {
        std::find_if(clients.begin(), clients.end(),
                     [winner_name](const Client &client)
                     { return client.name == winner_name; })
            ->nwins++;
    }

    int get_client_fd(std::string name)
    {
        return std::find_if(clients.begin(), clients.end(),
                            [name](const Client &client)
                            { return client.name == name; })
            ->fd;
    }

    void send_result()
    {
        char buffer[BUFFER_SIZE], tmpbuf[BUFFER_SIZE];
        memset(buffer, 0, BUFFER_SIZE);
        strcat(buffer, "\nFinal scores:\n");
        for (const auto &client : clients)
        {
            strcat(buffer, client.name.c_str());
            memset(tmpbuf, 0, BUFFER_SIZE);
            sprintf(tmpbuf, ": %d\n", client.nwins);
            strcat(buffer, tmpbuf);
        }
        sendto(bcfd, buffer, strlen(buffer), 0, (struct sockaddr *)&bcaddr, sizeof(bcaddr));
    }

private:
    struct Client
    {
        std::string name;
        int fd;
        int nwins = 0;
    };

    int bcfd;
    struct sockaddr_in bcaddr;
    std::vector<Client> clients;
};

class Room
{
public:
    int fd;

    Room(char *ipaddr, uint16_t uc_port, uint16_t bc_port)
        : fd(make_socket(SOCK_STREAM)),
          bcfd(make_socket(SOCK_DGRAM, true)),
          bcaddr(make_addr(bcfd, BROADCAST_IP, bc_port)),
          players(NUM_PLAYERS)
    {
        make_addr(fd, ipaddr, uc_port, true);
    }

    bool is_full() { return find_fd(players, INVALID_FD) == players.end(); }

    void add_player(int fd, std::string name)
    {
        auto empty_player = find_fd(players, INVALID_FD);
        empty_player->fd = fd;
        empty_player->name = name;
    }

    void start_game()
    {
        for (auto &player : players)
            send(player.fd, CHOICES, strlen(CHOICES), 0);
    }

    bool is_player(int fd)
    {
        return find_fd(players, fd) != players.end();
    }

    void player_choice(int player_fd, std::string choice)
    {
        find_fd(players, player_fd)->choice = choice_map[choice];
    }

    bool did_all_players_choose()
    {
        for (auto &player : players)
            if (player.choice == Empty)
                return false;

        winner = decide_winner();
        return true;
    }

    std::string get_winner_name()
    {
        return winner != players.end() ? winner->name : NO_WINNER;
    }

    void send_result()
    {
        char buffer[BUFFER_SIZE];
        memset(buffer, 0, BUFFER_SIZE);
        if (winner == players.end())
        {
            strcat(buffer, players[0].name.c_str());
            strcat(buffer, " and ");
            strcat(buffer, players[1].name.c_str());
            strcat(buffer, " were equal.\n");
        } else
        {
            strcat(buffer, winner->name.c_str());
            strcat(buffer, " won the game. ");
            for (auto player_it = players.begin(); player_it != players.end(); player_it++)
                if (winner != player_it)
                {
                    strcat(buffer, player_it->name.c_str());
                    strcat(buffer, " lost the game.\n");
                }
        }

        sendto(bcfd, buffer, strlen(buffer), 0, (struct sockaddr *)&bcaddr, sizeof(bcaddr));
    }

    std::vector<std::string> get_players_name() const
    {
        std::vector<std::string> players_name(NUM_PLAYERS);
        for (int i = 0; i < NUM_PLAYERS; i++)
            players_name[i] = players[i].name;
        return players_name;
    }

    void end_game(std::vector<pollfd> &pfds)
    {
        for (auto &player : players)
        {
            pfds.erase(find_fd(pfds, player.fd));
            close(player.fd);
            player.fd = INVALID_FD;
            player.choice = Empty;
        }
    }

private:
    enum Choice
    {
        Empty,
        Rock,
        Paper,
        Scissors,
        Nothing
    };

    struct Player
    {
        int fd = INVALID_FD;
        std::string name;
        enum Choice choice = Empty;
    };

    int bcfd;
    struct sockaddr_in bcaddr;
    std::vector<Player> players;
    std::vector<Room::Player>::iterator winner;

    std::map<std::string, enum Choice> choice_map = {
        {"rock", Rock},
        {"paper", Paper},
        {"scissors", Scissors},
        {NOT_CHOOSE, Nothing}
    };

    std::vector<Player>::iterator decide_winner()
    {
        if (players[0].choice == players[1].choice)
            return players.end();
        if ((players[0].choice == Rock && players[1].choice == Paper) ||
            (players[0].choice == Paper && players[1].choice == Scissors) ||
            (players[0].choice == Scissors && players[1].choice == Rock) ||
            players[0].choice == Nothing)
            return players.begin() + 1;
        return players.begin();
    }
};

void send_available_rooms(std::vector<Room> rooms, int fd)
{
    char buffer[BUFFER_SIZE], tmpbuf[BUFFER_SIZE];
    memset(buffer, 0, BUFFER_SIZE);
    sprintf(buffer, "Available Rooms:");
    for (int i = 0; i < rooms.size(); i++)
        if (rooms[i].is_full() == false)
        {
            memset(tmpbuf, 0, BUFFER_SIZE);
            sprintf(tmpbuf, " %d", i + 1);
            strcat(buffer, tmpbuf);
        }
    memset(tmpbuf, 0, BUFFER_SIZE);
    sprintf(tmpbuf, "\n");
    strcat(buffer, tmpbuf);
    send(fd, buffer, strlen(buffer), 0);
}

std::vector<Room>::iterator find_room(std::vector<Room> &rooms, int player_fd)
{
    return std::find_if(rooms.begin(), rooms.end(),
                        [player_fd](Room &room)
                        { return room.is_player(player_fd); });
}

int main(int argc, char *argv[])
{
    if (argc != 4)
        perror("Invalid Arguments");

    char *ipaddr = argv[1];
    uint16_t port = strtol(argv[2], NULL, 10);
    int nrooms = strtol(argv[3], NULL, 10);

    char buffer[BUFFER_SIZE];

    std::vector<pollfd> pfds;
    pfds.push_back(pollfd{STDIN, POLLIN, 0});

    Server server(ipaddr, port, port + 1);
    pfds.push_back(pollfd{server.fd, POLLIN, 0});
    write(1, SERVER_LAUNCHED, strlen(SERVER_LAUNCHED));

    std::vector<Room> rooms;
    for (int i = 0; i < nrooms; i++)
    {
        std::pair<uint16_t, uint16_t> room_ports = get_room_ports(port, i + 1);
        rooms.emplace_back(ipaddr, room_ports.first, room_ports.second);
        pfds.push_back(pollfd{rooms[i].fd, POLLIN, 0});
    }

    bool continue_game = true;
    int requester_client_fd = -1;
    while (continue_game)
    {
        if (poll(pfds.data(), (nfds_t)(pfds.size()), -1) == -1)
            perror("FAILED: Poll");

        for (size_t i = 0; i < pfds.size(); ++i)
        {
            if (pfds[i].revents & POLLIN)
            {
                int fd = pfds[i].fd;
                if (fd == STDIN)
                {
                    memset(buffer, 0, BUFFER_SIZE);
                    read(STDIN, buffer, BUFFER_SIZE);
                    if (strcmp(buffer, "end_game\n") == 0)
                    {
                        server.send_result();
                        continue_game = false;
                        break;
                    }
                }
                else if (fd == server.fd) // new user
                {
                    int new_client_fd = accept(server.fd, nullptr, nullptr);
                    pfds.push_back(pollfd{new_client_fd, POLLIN, 0});
                    write(STDOUT, NEW_CLIENT, strlen(NEW_CLIENT));
                    send(new_client_fd, ASK_NAME, strlen(ASK_NAME), 0);
                }
                else if (find_fd(rooms, fd) != rooms.end()) // new player
                {
                    std::vector<Room>::iterator room_it = find_fd(rooms, fd);
                    int new_client_fd = accept(room_it->fd, nullptr, nullptr);
                    if (room_it->is_full())
                    {
                        send(new_client_fd, FULL_ROOM, strlen(FULL_ROOM), 0);
                        close(new_client_fd);
                        send_available_rooms(rooms, requester_client_fd);

                    }
                    else // add to room
                    {
                        write(STDOUT, NEW_PLAYER, strlen(NEW_PLAYER));
                        std::string player_name = server.get_client_name(requester_client_fd);
                        room_it->add_player(new_client_fd, player_name);
                        pfds.push_back(pollfd{new_client_fd, POLLIN, 0});
                        if (room_it->is_full())
                            room_it->start_game();
                    }
                }
                else // message from user
                {
                    if (find_room(rooms, fd) != rooms.end()) // player in game
                    {
                        std::vector<Room>::iterator room_it = find_room(rooms, fd);
                        memset(buffer, 0, BUFFER_SIZE);
                        recv(fd, buffer, BUFFER_SIZE, 0);
                        room_it->player_choice(fd, buffer);
                        if (room_it->did_all_players_choose())
                        {
                            std::string winner_name = room_it->get_winner_name();
                            if (winner_name != NO_WINNER)
                                server.increase_score(winner_name);
                            room_it->send_result();
                            std::vector<std::string> players_name = room_it->get_players_name();
                            room_it->end_game(pfds);
                            for (auto player_name : players_name)
                            {
                                int client_fd = server.get_client_fd(player_name);
                                send_available_rooms(rooms, client_fd);
                            }
                        }
                    }
                    else if (server.is_registered(fd)) // massage from client
                    {
                        memset(buffer, 0, BUFFER_SIZE);
                        if (recv(fd, buffer, BUFFER_SIZE, 0) == 0) // client was closed
                        {
                            server.remove_client(fd);
                            pfds.erase(find_fd(pfds, fd));
                            close(fd);
                        }
                        else // joining room request
                        {
                            int room_num = strtol(buffer, NULL, 10);
                            requester_client_fd = fd;
                            std::pair<uint16_t, uint16_t> room_ports = get_room_ports(port, room_num);
                            memset(buffer, 0, BUFFER_SIZE);
                            sprintf(buffer, "%d", room_ports.first);
                            send(fd, buffer, strlen(buffer), 0);
                        }
                    }
                    else // registering
                    {
                        memset(buffer, 0, BUFFER_SIZE);
                        recv(fd, buffer, BUFFER_SIZE, 0);
                        server.register_client(buffer, fd);
                        send_available_rooms(rooms, fd);
                    }
                }
            }
        }
    }
}