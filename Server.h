#pragma once

#include <string>
#include <unordered_map>
#include <utility>
#include <stop_token>

#include "Socket.h"
#include "ServerSocket.h"
#include "IOContext.h"
#include "ThreadSafeStack.h"

struct EpollInfo;
enum class SocketState;

class Server 
{
	    int m_epoll = -1;
        int m_wake_fd  = -1;
        std::unordered_map<int, std::shared_ptr<IOContext> > m_contexts;
        std::unordered_map<int, std::unique_ptr<ServerSocket> > m_serverSockets; //if we need or not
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
        void UpdateClientSocket(int socket, int st, bool isSecure, SSL* ssl, EpollInfo *ei);

		Server(const Server&) = delete;
		Server& operator= (const Server&) = delete;

    private:
        
        void AddClientSocket(int socket, int socketType, int flag, SocketState nextState, bool isSecure, SSL* ssl=nullptr, EpollInfo* ei = nullptr);
        void AddSocket (int socket, bool isSecure);
        void DeleteSocket (int socket);
        bool SSLAccept(int addFlag, EpollInfo *eInfo, int acceptSocket, TLSContext *context);
};
