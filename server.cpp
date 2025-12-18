#include "includes.h"
#include "IPfuncs.h"
#include <queue>
#include <mutex>
#include <condition_variable>

#define BACKLOG 10
#define MAX_MSG_LEN 1024
#define FILE "history.txt"
#define HISTORY_SIZE 20

struct Message {
    int sender_fd;
    std::string content;
};

std::queue<Message> message_queue;
std::mutex queue_mutex;
std::condition_variable cv;

std::ofstream output_file;
std::vector<std::string> history;

void write_to_file() {
    output_file.open(FILE);
    output_file.clear();
    for (const auto& iter : history) {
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

void process_messages() {
    while (true) {
        std::unique_lock<std::mutex> lock(queue_mutex);
        cv.wait(lock, []{ return !message_queue.empty(); });
        
        Message msg = message_queue.front();
        message_queue.pop();
        lock.unlock();

        std::string response = "Echo: " + msg.content + " from socket: " + std::to_string(msg.sender_fd);

        send(msg.sender_fd, response.c_str(), response.length(), 0);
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
    hints.ai_flags = AI_PASSIVE;

    getaddrinfo(nullptr, argv[1], &hints, &ai);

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

    std:: cout << "Binding on 0.0.0.0:" << port << std:: endl;

    if (bind(listener, ai->ai_addr, ai->ai_addrlen) == -1) {
        perror("bind");
        return 1;
    }

    freeaddrinfo(ai);

    std::thread processor(process_messages);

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
                        for (const auto& iter : history) {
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
                            std::string full_msg = usernames[i] + ": " + std::string(buffer);
                            
                            {
                                std::lock_guard<std::mutex> lock(queue_mutex);
                                message_queue.push({i, full_msg});
                            }
                            cv.notify_one();

                            std::cout << full_msg << std::endl;
                            if (history.size() >= HISTORY_SIZE) {
                                history.erase(history.begin());
                            }
                            history.push_back(full_msg);
                        }
                    }
                } 
            }
        }
    }
    wait_for_input.join();
    processor.join();
    return 0;
}