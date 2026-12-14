#pragma once

#include <string>
#include <unordered_map>
#include <utility>
#include <stop_token>

#include "Socket.h"
#include "ServerSocket.h"
#include "IOContext.h"
#include "ThreadSafeStack.h"

class Server 
{
	    int m_epoll = -1;
        int m_wake_fd  = -1;
        std::unordered_map<int, std::shared_ptr<IOContext> > m_contexts;
        std::unordered_map<int, std::unique_ptr<ServerSocket> > m_serverSockets;
        TLSContext m_tlsContext;

	public:
           
		Server ();
		~Server ();

		void AddClients(std::stop_token st, ThreadSafeStack &stack, bool isRet=false);
        void CreateEpoll();

        int GetStopFd()
        {
            return m_wake_fd;
        }

        void AddSocket(std::unique_ptr<ServerSocket> s);
        //void AddSocket(SocketType st, bool isUpdate);

        void UpdateSocket(int socket, SocketType socketType);

		Server(const Server&) = delete;
		Server& operator= (const Server&) = delete;

    private:
        
        void AddClientSocket(int socket, SocketType st, bool isUpdate=true);
        void AddSocket (int socket);
        void DeleteSocket (int socket);
};
