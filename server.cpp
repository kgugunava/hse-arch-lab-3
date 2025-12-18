#include "includes.h"
#include "IPfuncs.h"

#define BACKLOG 10
#define MAX_MSG_LEN 1024
#define FILE "history.txt"
#define HISTORY_SIZE 20

std::ofstream output_file;
std::vector<std::string> history;

void write_to_file() {
    output_file.open(FILE);
    output_file.clear();
    for (std::string iter : history) {
        output_file << iter << std::endl;
    }
    output_file.close();
}

void quit(int sockfd) {
    while (true) {    
        std::string msg;
        std::getline(std::cin, msg);
        if (msg == "~quit" || msg == "~exit") {
            close(sockfd);
            write_to_file();
            exit(0);
        }
    }
}

int main(int argc, char const *argv[]) {

    if (argc <= 1) {
        std::cerr << "Usage: ./server \"port\"" << std::endl;
        return 1;
    }
    unsigned short int port;
    try {
        port = std::stoi(argv[1]); 
        if (port < 0 || port > 65535) { throw std::runtime_error("Wrong port format"); }
    } catch (...) { 
        std::cerr << "Something went wrong, check port typed correctly" << std::endl;
        return 1;
    }
    
    int listener;
    struct addrinfo hints, *ai;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_NUMERICHOST;

    getaddrinfo(getIP().c_str(), argv[1], &hints, &ai);

    listener = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);

    if (listener == -1) {
        perror("socket");
        return 1;   
    }

    int yes = 1;
    if(setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(int)) == -1) {
        perror("setsockopt");
        return 1;
    }

    std:: cout << "Binding on " << getIP() << ":" << port << std:: endl;

    if (bind(listener, ai->ai_addr, ai->ai_addrlen) == -1) {
        perror("bind");
        return 1;
    }

    freeaddrinfo(ai);


    std::ifstream input_file;
    input_file.open(FILE);
    std::string line;
    if (input_file.is_open()) {
        while(std::getline(input_file, line)) {
            history.push_back(line);
            std::cout << line << std::endl;
        }
        input_file.close();
    }

    std::thread wait_for_input([listener]() { quit(listener); });

    fd_set master, read_fds;
    int fdmax;
    FD_ZERO(&master);
    FD_ZERO(&read_fds);

    if (listen(listener, BACKLOG) == -1) {
        perror("listen");
        return 1;
    }

    FD_SET(listener, &master);
    fdmax = listener;

    struct sockaddr_storage their_addr;
    int new_fd, recv_bytes;
    struct sockaddr_storage remoteaddr;
    socklen_t addrlen;
    std::unordered_map<int, std::string> usernames;

    while (true) {
        read_fds = master;
        if (select(fdmax + 1, &read_fds, NULL, NULL, NULL) == -1) {
            perror("select");
            return 1;
        }

        for (int i = 0; i <= fdmax; i++) {
            if (FD_ISSET(i, &read_fds)) {
                if (i == listener) {
                    addrlen = sizeof(remoteaddr);
                    new_fd = accept(listener, (struct sockaddr *) &remoteaddr, &addrlen);
                    if (new_fd == -1) {
                        perror("accept");
                    } else {
                        FD_SET(new_fd, &master);
                        fdmax = (fdmax >= new_fd) ? fdmax : new_fd;
                        for (std::string iter : history) {
                            std::this_thread::sleep_for(std::chrono::milliseconds(1));
                            if (send(new_fd, iter.c_str(), sizeof(iter.c_str()), 0) == -1) {
                                perror("send");
                            }
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                        if (send(new_fd, "Connected to server | Type your nickname:", sizeof("Connected to server | Type your nickname:"), 0) == -1) {
                            perror("send");
                        }
                    }
                } else {
                    char buffer[MAX_MSG_LEN] = {};
                    recv_bytes = recv(i, buffer, sizeof(buffer), 0);
                    if (recv_bytes <= 0) {
                        if (recv_bytes == 0) {
                            std::cerr << usernames[i] << " left" << std::endl;
                        } else {
                            perror("recv");
                        }
                        close(i);
                        FD_CLR(i, &master);
                        usernames.erase(i);
                    } else {
                        if (usernames.find(i) == usernames.end()) {
                            usernames[i] = buffer;
                        } else {
                            strcpy(buffer, (usernames[i] + ": " + std::string(buffer)).c_str());
                            std::cout << buffer << std::endl;
                            if (history.size() >= HISTORY_SIZE) {
                                history.erase(history.begin());
                            }
                            history.push_back(buffer);
                            for (int j = 0; j <= fdmax; j++) {
                                if (FD_ISSET(j, &master)) {
                                    if (j != listener && j != i) {
                                        if (send(j, buffer, sizeof(buffer), 0) == -1) {
                                            perror("send");
                                        }
                                    }
                                }
                            }
                        }
                    }
                } 
            }
        }
    }
    wait_for_input.join();
    return 0;
}
