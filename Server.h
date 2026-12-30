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

namespace 
{
    uint64_t now();
}

class Server 
{
        TLSContext m_tlsContext;
	    int m_epoll = -1;
        int m_wake_fd  = -1;
        std::unordered_map<int, std::shared_ptr<IOContext> > m_contexts;
        std::unordered_map<int, std::unique_ptr<ServerSocket> > m_serverSockets; //TODO: do we need or not

        struct EStorage
        {
            std::list< std::pair<int64_t, EpollInfo*> > m_acceptEpolls;
            std::map<EpollInfo*, std::list< std::pair<int64_t, EpollInfo*> >::iterator> m_delEpoll; 

            void Add(EpollInfo *ep)
            { 
                m_acceptEpolls.push_back({now(),ep});
                m_delEpoll.insert({ep, --m_acceptEpolls.end() });
            }

            void Delete(EpollInfo *ep)
            {
                auto p =  m_delEpoll.find(ep);
                if (p!=end(m_delEpoll))
                {
                    auto d = p->second;
                    m_delEpoll.erase(p);
                    m_acceptEpolls.erase(d);
                }
            }

            void Erase()
            {
                std::erase_if(m_acceptEpolls, [] (auto& pair)
                {
                    delete pair.second;
                    return true;
                }
                );
            }

        } m_estorage;

	public:
           
		Server ();
		~Server ();

		void AddClients(std::stop_token st, ThreadSafeStack &stack, bool isRet=false);
        //void CreateEpoll();

        int GetStopFd()
        {
            return m_wake_fd;
        }

        void AddSocket(std::unique_ptr<ServerSocket> s);
        void UpdateClientSocket(int socket, int state,  EpollInfo *ei);

		Server(const Server&) = delete;
		Server& operator= (const Server&) = delete;

    private:
        
        bool AddClientSocket(int socket, int socketType, int flag, EpollInfo *ep=nullptr);
        EpollInfo* AddSocket (int socket, bool isSecure);
        void DeleteSocket (int socket, EpollInfo *ep);

        void AcceptSecure(int acceptSocket);
        void ContinueAccept(int socket, EpollInfo *ei);
};
