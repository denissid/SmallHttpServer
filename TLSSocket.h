#pragma once

#include <iostream>

#include <openssl/crypto.h>
#include <openssl/x509.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/err.h>

#include "HTTPPacket.h"
#include "SocketHelper.h"
#include "TLSContext.h"
#include "Socket.h"
#include "EpollInfo.h"

class TLSSocket: public Socket
{
        int m_socket = -1;
        SSLPtr m_ssl = nullptr;
        TLSContext *m_context=nullptr;
        
    public:

        TLSSocket(int socket, TLSContext *context);
        TLSSocket(int socket, SSLPtr ssl);
        ~TLSSocket();

        bool Connect(const std::string &hostname);
        //bool Accept();
        void SetTimeout ();
        bool IsAlive() const;
        void Close(int retCode);

        std::tuple<int, ssize_t> ReadPacket (Buffer& buffer, size_t size, size_t offset) const;
        std::tuple<int, ssize_t> WritePacket(const Buffer& buffer, size_t size, size_t offset) const;

        int Get() const
        {
            return m_socket;
        }

        SSLPtr GetSSL() const
        {
            return m_ssl;
        }

        void shutdown();

        TLSSocket(const TLSSocket&) = delete;
        TLSSocket &operator= (const TLSSocket &) = delete;

 //       static SSL* CreateSSL(int socket, TLSContext *context);
        
};

