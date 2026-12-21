#pragma once
#include <openssl/ssl.h>

enum class SocketState
{
    ACCEPT,
    ACCEPT_SSL,
    CLIENT,
    INTERRUPT
};

struct EpollInfo
{
    SocketState m_socketState;
    int m_socket = -1;
    bool m_isSecure = false;
    SSL* m_ssl = nullptr;

    EpollInfo(SocketState st, int socket, bool isSecure, SSL *ssl):
        m_socketState(st), m_socket(socket), m_isSecure(isSecure), m_ssl(ssl)
    {
    }
};


