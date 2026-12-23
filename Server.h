#pragma once

#include <string>
#include <unordered_map>
#include <utility>
#include <stop_token>
#include <list>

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

        std::list< std::pair<int64_t, EpollInfo*> > m_acceptEpolls;
        std::map<EpollInfo*, std::list< std::pair<int64_t, EpollInfo*> >::iterator> m_delEpoll; 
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
        
        bool AddClientSocket(int socket, int socketType, int flag, EpollInfo* ep=nullptr);
        EpollInfo* AddSocket (int socket, bool isSecure);
        void DeleteSocket (int socket, EpollInfo *ep);
        bool SSLAccept(int addFlag, EpollInfo *eInfo, int acceptSocket, TLSContext *context);
};
