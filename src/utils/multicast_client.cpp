#include <string.h>

#include "multicast_client.h"
#include "socket_client_udp.h"

bool MultiCastClient::set_expected_sender (const char *address)
{
    filter_sender = inet_pton (AF_INET, address, &expected_sender) == 1;
    return filter_sender;
}

///////////////////////////////
/////////// WINDOWS ///////////
//////////////////////////////
#ifdef _WIN32

#pragma comment(lib, "Ws2_32.lib")
#pragma comment(lib, "Mswsock.lib")
#pragma comment(lib, "AdvApi32.lib")


MultiCastClient::MultiCastClient (const char *ip_addr, int port)
{
    this->ip_addr = ip_addr;
    this->port = port;
    client_socket = INVALID_SOCKET;
    memset (&socket_addr, 0, sizeof (socket_addr));
    wsa_initialized = false;
}

int MultiCastClient::init ()
{
    if (wsa_initialized)
    {
        return (int)MultiCastReturnCodes::SOCKET_ALREADY_CREATED_ERROR;
    }
    WSADATA wsadata;
    int res = WSAStartup (MAKEWORD (2, 2), &wsadata);
    if (res != 0)
    {
        return (int)MultiCastReturnCodes::WSA_STARTUP_ERROR;
    }
    wsa_initialized = true;
    socket_addr.sin_family = AF_INET;
    socket_addr.sin_port = htons (port);
    socket_addr.sin_addr.s_addr = htonl (INADDR_ANY);
    client_socket = socket (AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (client_socket == INVALID_SOCKET)
    {
        return (int)MultiCastReturnCodes::CREATE_SOCKET_ERROR;
    }

    // ensure that library will not hang in blocking recv/send call
    DWORD timeout = 5000;
    DWORD value = 1;
    DWORD buf_size = 65000;
    setsockopt (client_socket, SOL_SOCKET, SO_REUSEADDR, (char *)&value, sizeof (value));
    setsockopt (client_socket, SOL_SOCKET, SO_RCVTIMEO, (char *)&timeout, sizeof (timeout));
    setsockopt (client_socket, SOL_SOCKET, SO_SNDTIMEO, (char *)&timeout, sizeof (timeout));
    setsockopt (client_socket, SOL_SOCKET, SO_SNDBUF, (const char *)&buf_size, sizeof (buf_size));
    setsockopt (client_socket, SOL_SOCKET, SO_RCVBUF, (const char *)&buf_size, sizeof (buf_size));

    if (bind (client_socket, (const struct sockaddr *)&socket_addr, sizeof (socket_addr)) != 0)
    {
        return (int)MultiCastReturnCodes::BIND_ERROR;
    }

    struct ip_mreq mreq;
    if (inet_pton (AF_INET, ip_addr.c_str (), &mreq.imr_multiaddr.s_addr) == 0)
    {
        return (int)MultiCastReturnCodes::PTON_ERROR;
    }
    char interface_ip[80];
    // use google dns ip to get local address in network
    res = SocketClientUDP::get_local_ip_addr ("8.8.8.8", 53, interface_ip);
    if (res != (int)SocketClientUDPReturnCodes::STATUS_OK)
    {
        // use INADDR_ANY if failed to connect, it works only for localhost
        mreq.imr_interface.s_addr = htonl (INADDR_ANY);
    }
    else
    {
        // use local ip in network
        if (inet_pton (AF_INET, interface_ip, &mreq.imr_interface.s_addr) == 0)
        {
            return (int)MultiCastReturnCodes::PTON_ERROR;
        }
    }
    if (setsockopt (client_socket, IPPROTO_IP, IP_ADD_MEMBERSHIP, (char *)&mreq, sizeof (mreq)) !=
        0)
    {
        return (int)MultiCastReturnCodes::SET_OPT_ERROR;
    }

    return (int)MultiCastReturnCodes::STATUS_OK;
}

int MultiCastClient::recv (void *data, int size)
{
    struct sockaddr_in sender = {};
    int len = sizeof (sender);
    int res = recvfrom (client_socket, (char *)data, size, 0, (sockaddr *)&sender, &len);
    if ((res > 0) && filter_sender && (sender.sin_addr.s_addr != expected_sender.s_addr))
    {
        return 0;
    }
    if (res == SOCKET_ERROR)
    {
        return -1;
    }
    return res;
}

void MultiCastClient::close ()
{
    if (client_socket != INVALID_SOCKET)
    {
        closesocket (client_socket);
    }
    client_socket = INVALID_SOCKET;
    if (wsa_initialized)
    {
        WSACleanup ();
        wsa_initialized = false;
    }
}

///////////////////////////////
//////////// UNIX /////////////
///////////////////////////////
#else

#include <netinet/in.h>
#include <netinet/tcp.h>


MultiCastClient::MultiCastClient (const char *ip_addr, int port)
{
    this->ip_addr = ip_addr;
    this->port = port;
    client_socket = -1;
    memset (&socket_addr, 0, sizeof (socket_addr));
}

int MultiCastClient::init ()
{
    client_socket = socket (AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (client_socket < 0)
    {
        return (int)MultiCastReturnCodes::CREATE_SOCKET_ERROR;
    }

    socket_addr.sin_family = AF_INET;
    socket_addr.sin_port = htons (port);
    socket_addr.sin_addr.s_addr = htonl (INADDR_ANY);

    // ensure that library will not hang in blocking recv/send call
    struct timeval tv;
    tv.tv_sec = 5;
    tv.tv_usec = 0;
    int value = 1;
    int buf_size = 65000;
    setsockopt (client_socket, SOL_SOCKET, SO_REUSEADDR, &value, sizeof (value));
    setsockopt (client_socket, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof (tv));
    setsockopt (client_socket, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof (tv));
    setsockopt (client_socket, SOL_SOCKET, SO_RCVBUF, &buf_size, sizeof (buf_size));
    setsockopt (client_socket, SOL_SOCKET, SO_SNDBUF, &buf_size, sizeof (buf_size));

    if (bind (client_socket, (const struct sockaddr *)&socket_addr, sizeof (socket_addr)) != 0)
    {
        return (int)MultiCastReturnCodes::BIND_ERROR;
    }

    struct ip_mreq mreq;
    if (inet_pton (AF_INET, ip_addr.c_str (), &mreq.imr_multiaddr.s_addr) == 0)
    {
        return (int)MultiCastReturnCodes::PTON_ERROR;
    }
    char interface_ip[80];
    // use google dns ip to get local address in network
    int res = SocketClientUDP::get_local_ip_addr ("8.8.8.8", 53, interface_ip);
    if (res != (int)SocketClientUDPReturnCodes::STATUS_OK)
    {
        // use INADDR_ANY if failed to connect, it works only for localhost
        mreq.imr_interface.s_addr = htonl (INADDR_ANY);
    }
    else
    {
        // use local ip in network
        if (inet_pton (AF_INET, interface_ip, &mreq.imr_interface.s_addr) == 0)
        {
            return (int)MultiCastReturnCodes::PTON_ERROR;
        }
    }
    if (setsockopt (client_socket, IPPROTO_IP, IP_ADD_MEMBERSHIP, (char *)&mreq, sizeof (mreq)) !=
        0)
    {
        return (int)MultiCastReturnCodes::SET_OPT_ERROR;
    }

    return (int)MultiCastReturnCodes::STATUS_OK;
}

int MultiCastClient::recv (void *data, int size)
{
    struct sockaddr_in sender = {};
    socklen_t len = (socklen_t)sizeof (sender);
    int res = recvfrom (client_socket, (char *)data, size, 0, (sockaddr *)&sender, &len);
    if ((res > 0) && filter_sender && (sender.sin_addr.s_addr != expected_sender.s_addr))
    {
        return 0;
    }
    return res;
}

void MultiCastClient::close ()
{
    if (client_socket != -1)
    {
        ::close (client_socket);
    }
    client_socket = -1;
}

#endif
