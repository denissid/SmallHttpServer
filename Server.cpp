#include "Server.h"

#include <iostream>
#include <atomic>
#include <algorithm>

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>

#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <future>

#include "Exceptions.h"
#include "Logger.h"
#include "ClientSocket.h"
#include "Options.h"

using namespace std;


namespace 
{
	const int max_events = 300;
}

Server::Server (): m_epoll(-1), m_tlsContext(true)
{
	log("Create epoll descriptor");
	m_epoll = epoll_create1(0);
	if (m_epoll==-1)
	{
		throw NetException("Error epoll create");
	}

    m_wake_fd = eventfd(0, O_NONBLOCK|FD_CLOEXEC);
    epoll_event ev{};
    ev.events = EPOLLIN;
    ev.data.fd = m_wake_fd;
    epoll_ctl(m_epoll, EPOLL_CTL_ADD, m_wake_fd, &ev);
}

std::shared_ptr<IOContext> Server::WaitClients(std::stop_token st)
{
    static auto callback = [this](int i, SocketType tp) {
     UpdateSocket(i, tp);
    };


    log("before removed ", m_contexts.size() );
    int cdel = erase_if(m_contexts, [](auto &pair){ return pair.second->IsClose(); } );
    if (cdel>0)
    {
        log("sockets were removed ", cdel, " ", m_contexts.size() );
    }

	do
	{
		epoll_event Events[max_events] = {0};
		const size_t countEvents = epoll_wait(m_epoll, Events, max_events, -1);
		if (countEvents==-1)
		{
			perror("WaitClient ");
			throw NetException("Error epoll_wait create");
		}

        log("Count events ", countEvents);

		for ( size_t i = 0; i < countEvents; ++i)
		{
            int socket = Events[i].data.fd;
            if (socket==m_wake_fd)
            {
                uint64_t val;
                read(m_wake_fd, &val, sizeof(val));
                log("epoll_wait interrupted via eventfd!");
                return {nullptr};
            }

            log("master socket ", socket);
            auto it =  m_serverSockets.find(socket);

			if (it!=end(m_serverSockets))
			{
                    auto &s = it->second;
                    if (s->IsSecure())
                    {
                        log("Connect to secure socket 8080 ");
                        Acceptor acceptor(s->Get(), &m_tlsContext);
                        auto socket =  s->Accept(acceptor);
                        auto context = std::make_shared<IOContext>  (IOContext::Type::ReadBuffer, std::move(socket), callback);
                        auto r = m_contexts.insert( std::make_pair<int, std::shared_ptr<IOContext> > (context->GetSocket()->Get(), std::move(context)) );
                        return r.first->second;
                    }
                    else
                    {
                        log("Connect to  socket  2000 ");
                        Acceptor acceptor(s->Get());
                        int clientSocket  = acceptor.AcceptSocket();
                        if (clientSocket<0)
                        {
                            logError("client socket return error");
                        }
                        SetNonblock(clientSocket);
                        AddClientSocket(clientSocket, SocketType::Read, false);
                    }
            }
            else
            {
                auto s = m_contexts.find(socket); 
                if (s==end(m_contexts))
                {
                    log("Create client socket and context ");
                    auto socketPtr = std::make_unique<ClientSocket>(socket);
                    auto context = std::make_shared<IOContext>  (IOContext::Type::ReadBuffer, std::move(socketPtr), callback);
                    auto r = m_contexts.insert( std::make_pair<int, std::shared_ptr<IOContext> > (context->GetSocket()->Get(), std::move(context)) );
                    return r.first->second;
                }
                else
                {
                    log("use already created client socket ");
                    return s->second;
                }
		    }
        }
	}
	while(!st.stop_requested());

    logError("Wait clients returned 0");
    return nullptr;
}

void Server::DeleteSocket (int socket)
{	
    epoll_event event = {0};
	event.data.fd = socket;
	event.events = EPOLLIN;
	int err = epoll_ctl(m_epoll, EPOLL_CTL_DEL, socket, &event);

	if (err==-1)
	{
		logError("epoll_ctl del", errno) ;
	}
}

void Server::AddSocket(std::unique_ptr<ServerSocket> s)
{
    AddSocket(s->Get());
    m_serverSockets.insert({s->Get(), std::move(s)});
}

void Server::AddSocket (int socket)
{	
    epoll_event event = {0};
	event.data.fd = socket;
	event.events = EPOLLIN;
	int err = epoll_ctl(m_epoll, EPOLL_CTL_ADD, socket, &event);
    if (err==-1)
	{
		logError("epoll_ctl add socket", errno);
		throw NetException("add socket in epoll");
	}
}

void Server::UpdateSocket(int socket, SocketType socketType)
{
    AddClientSocket(socket, socketType, true);
}

void Server::AddClientSocket(int socket, SocketType st, bool isUpdate)
{ 
    if (st==SocketType::None)
        throw NetException ("Unknown socket type");

    epoll_event event = {0};
	event.data.fd = socket;

    int flag = EPOLLIN; 
    if (st==SocketType::Write)
       flag |= EPOLLOUT;

	event.events = flag | EPOLLET| EPOLLONESHOT;
	int err = epoll_ctl(m_epoll, isUpdate ? EPOLL_CTL_MOD : EPOLL_CTL_ADD, socket, &event);
    if (err==-1)
	{
		logError("epoll_ctl add non blocksocket", errno);
		throw NetException("add socket in epoll");
	}
}

Server::~Server ()
{	
    for_each(begin(m_serverSockets), end(m_serverSockets), 
            [this] (auto &s)
            {
                DeleteSocket(s.second->Get());
            }
        );

}

