#pragma once

#ifdef _WIN32
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <string>
#include <stdlib.h>
#include <string.h>


enum class MultiCastReturnCodes : int
{
    STATUS_OK = 0,
    WSA_STARTUP_ERROR = 1,
    CREATE_SOCKET_ERROR = 2,
    BIND_ERROR = 3,
    PTON_ERROR = 4,
    SET_OPT_ERROR = 5,
    SOCKET_ALREADY_CREATED_ERROR = 6
};

class MultiCastClient
{

public:
    MultiCastClient (const char *port_name, int port);
    ~MultiCastClient ()
    {
        close ();
    }

    int init ();
    bool set_expected_sender (const char *address);
    int recv (void *data, int size);
    void close ();


private:
    std::string ip_addr;
    struct in_addr expected_sender = {};
    bool filter_sender = false;
    int port;
#ifdef _WIN32
    SOCKET client_socket;
    struct sockaddr_in socket_addr;
    bool wsa_initialized;
#else
    int client_socket;
    struct sockaddr_in socket_addr;
#endif
};
