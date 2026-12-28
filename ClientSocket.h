#pragma once 
#include <vector>
#include <string>
#include <tuple>

#include "Socket.h"
#include "EpollInfo.h"

class ClientSocket: public Socket
{
        int m_socket=-1;
        bool m_isNonBlock = true;

    public:

		ClientSocket (int socket);

        bool Connect(const std::string& ip, int port);
        void SetTimeout ();
		std::tuple<int, ssize_t> ReadPacket(Buffer& packet, size_t size, size_t offset) const;
		std::tuple<int, ssize_t> WritePacket (const Buffer& packet, size_t size, size_t offset) const;
        bool IsAlive() const;
        int Get() const
        {
            return m_socket;
        }

        SSLPtr GetSSL() const
        {
            return nullptr;
        }

		~ClientSocket ();

        ClientSocket(ClientSocket &&s)
        {
            m_socket = std::move(s.m_socket);
            m_isNonBlock = std::move(s.m_isNonBlock);
            s.m_socket = -1;
        }

        ClientSocket& operator= (ClientSocket &&s)
        {
            m_socket = std::move(s.m_socket);
            m_isNonBlock = std::move(s.m_isNonBlock);
            s.m_socket = -1;
            return *this;
        }

        ClientSocket(const ClientSocket&) = delete;
        ClientSocket& operator= (const ClientSocket&) = delete;

		void Close(int retCode);
};


