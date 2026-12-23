#pragma once

#include <string>
#include <memory>

#include "Socket.h"
#include "TLSSocket.h"
#include "SocketHelper.h"
#include "EpollInfo.h"


class ServerSocket
{
	    int m_socket = -1;
        bool m_isSecure = false;
        EpollInfo *m_EpollInfo = nullptr;
    public:

        ServerSocket():m_socket(-1){}
		ServerSocket(const std::string& address, const std::string &family, int port, bool isBlock = false, bool isSecure = false);
        ~ServerSocket();

        int Get() const;
        bool IsSecure() const;
        void AddEpollInfo(EpollInfo* ep);
        EpollInfo* GetEpoll() const
        {
            return m_EpollInfo;
        }

        ServerSocket& operator= (ServerSocket&& t);
        ServerSocket (ServerSocket&& t);

        ServerSocket(const ServerSocket&) = delete;
        ServerSocket& operator= (const ServerSocket&) = delete;

};
