#pragma once
#include <openssl/ssl.h>

enum class SocketState
{
    ACCEPT,
    ACCEPT_SSL,
    CLIENT,
    INTERRUPT
};

enum class SSLResult
{
    CONTINUE_READ,
    CONTINUE_WRITE,
    ERROR,
    READY
};


class EpollInfo
{
        SocketState m_socketState;
        int m_socket = -1;
        bool m_isSecure = false;
        SSL* m_ssl = nullptr;

    public:

    EpollInfo(SocketState st, int socket, bool isSecure, SSL *ssl):
        m_socketState(st), m_socket(socket), m_isSecure(isSecure), m_ssl(ssl)
    {
    }

    SocketState GetState() const
    {
        return m_socketState;
    }

    void Set(SocketState st)
    {
        m_socketState = st;
    }

    int GetSocket() const
    {
        return m_socket;
    }

    bool IsSecure() const
    {
        return m_isSecure;
    }

    SSLResult SSLAccept(int acceptSocket)
    {
        log("SSL accept ");

        int rets = SSL_accept(m_ssl);
        if (rets<=0)
        {
            logError ("Error SSL accept" ,rets);
            int ret = SSL_get_error(m_ssl, rets);
            if (ret==SSL_ERROR_WANT_READ || ret==SSL_ERROR_WANT_WRITE)
            {
                return ret==SSL_ERROR_WANT_READ ? SSLResult::CONTINUE_READ : SSLResult::CONTINUE_WRITE;
            }
            else
            {
                logError ("Error SSL_get_error" ,ret);
                return SSLResult::ERROR;
            }
        }
        return SSLResult::READY;
    }

    void CoutMessage() const
    {
        std::cout << "Using cipher" << SSL_get_cipher(m_ssl) << std::endl;
    }

    SSL* GET()
    {
        SSL* ret = m_ssl;
        //m_ssl=nullptr;
        return ret;
    }

    void FreeSSL()
    { 
        if (m_ssl!=nullptr)
        {
            SSL_free(m_ssl);
            m_ssl = nullptr;
        }
    }
    ~EpollInfo()
    {
        FreeSSL();
    }
};


