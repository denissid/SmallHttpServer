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
#include <cstring>

#include "Exceptions.h"
#include "Logger.h"
#include "ClientSocket.h"
#include "Options.h"
#include "EpollInfo.h"

using namespace std;


namespace 
{
	const int max_events = 2000;
    void printEventInfo(epoll_event &ev)
    {
        logError("ei==nullptr ", ev.data.fd, ev.events);
        switch(ev.events)
        {
            case EPOLLIN:
                {
                    log("EPOLLIN");
                    break;
                }
            case EPOLLOUT:
                {
                    log("EPOLLOUT");
                    break;
                }
            case EPOLLRDHUP:
                {
                    log("EPOLLRDHUP");
                    break;
                }
            case EPOLLPRI:
                {
                    log("EPOLLPRI");
                    break;
                }
            case EPOLLERR:
                {
                    log("EPOLLERR");
                    break;
                }
            case EPOLLHUP:
                {
                    log("EPOLLHUP");
                    break;
                }
        }
    }

    uint64_t now()
    {
        auto time = std::chrono::steady_clock::now().time_since_epoch();
        return std::chrono::duration_cast<std::chrono::milliseconds>(time).count(); 
    }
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
    ev.data.ptr = (void*)new EpollInfo(SocketState::INTERRUPT, m_wake_fd, false, nullptr);

    epoll_ctl(m_epoll, EPOLL_CTL_ADD, m_wake_fd, &ev);
}


void Server::AddClients(std::stop_token st, ThreadSafeStack &stack, bool isRet)
{
    static auto updateCallback = [this](int socket, int stype, bool isSecure, SSL* ssl, EpollInfo * ei) {
     UpdateClientSocket(socket, stype, isSecure, ssl, ei);
    };

    static auto deleteCallback = [this](int i, EpollInfo *ep) {
     DeleteSocket(i, ep);
    };

    do
    {
      int cdel = erase_if(m_contexts, [this](auto &pair)
                {
                    if (pair.second->IsCloseContext())
                    {
                        log("socket closed (", pair.first,")", pair.second->GetReason());
                        return true;
                    }
                    return false;
                } );
        if (cdel>0)
        {
            log("sockets were removed ", cdel, " ", m_contexts.size() );
        }

		epoll_event Events[max_events] = {0};
        logError("epoll wait");
		size_t countEvents = epoll_wait(m_epoll, Events, max_events, -1);
		if (countEvents==-1)
		{
            if (errno == EINTR)
            {
                //strace fix
                continue;
            }
			perror("epoll waits ");
			throw NetException("Error epoll_wait create");
		}

		for ( size_t i = 0; i < countEvents; ++i)
		{
            EpollInfo* ei = (EpollInfo*)Events[i].data.ptr;
            if (ei==nullptr)
            {
                printEventInfo(Events[i]);
                break;
            }
            printEventInfo(Events[i]);
            int socket = ei->GetSocket();

            log("socket ", socket);
            if (ei->GetState()==SocketState::INTERRUPT)
            {
                logError("INTERRUPTION ");
                uint64_t val=0;
                read(m_wake_fd, &val, sizeof(val));
                log("epoll_wait interrupted via eventfd!");
                delete ei;

                return;
            }
            else
            if (ei->GetState()==SocketState::ACCEPT)
            {
                log("accept socket", socket);

                Acceptor acceptor(socket);
                int acceptSocket  = acceptor.AcceptSocket();
                if (acceptSocket<0)
                {
                    countEvents = 0;
                    logError("client socket return error ", std::strerror(errno), " client socket {", socket,"} " );
                    throw NetException("acceptor return error ");
                }

                if (!ei->IsSecure())
                {
                    log("accept not secure i= ", i," n= ", countEvents);
                    SetNonblock(acceptSocket);

                    EpollInfo *ci = new EpollInfo(SocketState::CLIENT, acceptSocket, false, nullptr);
                    if (!AddClientSocket(acceptSocket, EPOLLIN, EPOLL_CTL_ADD, ci))
                    {
                        delete ci;
                    }
                    else
                    {
                        m_acceptEpolls.push_back({now(),ci});
                        m_delEpoll.insert({ci, --m_acceptEpolls.end() });
                    }
                }
                else
                {
                   log("accept secure i= ", i," n= ", countEvents);

                   log("create SSL ");
                   SSL* ssl = TLSSocket::CreateSSL(acceptSocket, &m_tlsContext);

                   EpollInfo *ci = new EpollInfo(SocketState::CLIENT, acceptSocket, true, ssl);
                   SetNonblock(acceptSocket);

                   auto ares = ci->SSLAccept(acceptSocket);
                   if (ares==SSLResult::CONTINUE_READ || ares==SSLResult::CONTINUE_WRITE)
                   {
                        ci->Set(SocketState::ACCEPT_SSL);
                        AddClientSocket(acceptSocket, ares==SSLResult::CONTINUE_READ ? EPOLLIN : EPOLLOUT, EPOLL_CTL_ADD, ci);
                   }
                   else
                   if (ares==SSLResult::ERROR)
                   {
                       ERR_print_errors_fp(stderr);
                       logError ("free ssl");
                       SSL_free(ssl);
                       ssl = nullptr;
                   }
                   else
                   {
                        ci->Set(SocketState::CLIENT);
                        if (!AddClientSocket(acceptSocket, EPOLLIN, EPOLL_CTL_ADD, ci))
                        {
                            SSL_free(ssl);
                            ssl=nullptr;
                            delete ci;
                        }
                        else
                        {
                            m_acceptEpolls.push_back({now(),ci});
                            m_delEpoll.insert({ci, --m_acceptEpolls.end() });
                        }
                   }
                }
            }
            else
            if (ei->GetState()==SocketState::ACCEPT_SSL)
            {
                auto ares = ei->SSLAccept(socket);
                if (ares==SSLResult::CONTINUE_READ || ares==SSLResult::CONTINUE_WRITE)
                {
                    ei->Set(SocketState::ACCEPT_SSL);
                    AddClientSocket(socket, ares==SSLResult::CONTINUE_READ ? EPOLLIN : EPOLLOUT, EPOLL_CTL_MOD, ei);
                }
                else
                if (ares==SSLResult::ERROR)
                {
                    ERR_print_errors_fp(stderr);
                    logError ("free ssl");
                    ei->FreeSSL();
               }
               else
               {
                    ei->Set(SocketState::CLIENT);
                    ei->CoutMessage();
                    AddClientSocket(socket, EPOLLIN, EPOLL_CTL_MOD, ei);
               }
            }
            else
            if (ei->GetState()==SocketState::CLIENT)
            {
                auto p =  m_delEpoll.find(ei);
                if (p!=end(m_delEpoll))
                {
                    auto d = p->second;
                    m_delEpoll.erase(p);
                    m_acceptEpolls.erase(d);
                }


                auto s = m_contexts.find(socket);
                if (s==end(m_contexts))
                {

                    unique_ptr<Socket> usocket;

                    if (!ei->IsSecure())
                    {
                        log("Create client socket and context ", socket);
                        usocket = std::make_unique<ClientSocket>(socket);
                    }
                    else
                    {
                        log("Create client secure socket and context ");
                        auto ssl = ei->GET();
                        usocket = std::make_unique<TLSSocket>(socket, ssl);
                    }

                    auto context = std::make_shared<IOContext>  (IOContext::Type::ReadBuffer, std::move(usocket), updateCallback, deleteCallback, (EpollInfo*)Events[i].data.ptr);
                    log("insert contexts socket ",context->GetSocket()->Get());
                    auto r = m_contexts.insert( std::make_pair<int, std::shared_ptr<IOContext> > (context->GetSocket()->Get(), std::move(context)) );
                    log("number of contexts ", m_contexts.size());
                    assert(r.second);
                    stack.AddContext(r.first->second);

                    if (isRet)
                       return;
                }
                else
                {
                    log("use already created client socket ", s->second->GetSocket()->Get());
                    stack.AddContext(s->second);
                    if(isRet)
                        return;
                }
            }

        }
	}
	while(!st.stop_requested());
}


void Server::DeleteSocket (int socket, EpollInfo *ep)
{
    if (socket<0)
        return;

    logError("del socket fromt epoll", socket) ;
    epoll_event event = {0};
	event.data.ptr = ep;

	int err = epoll_ctl(m_epoll, EPOLL_CTL_DEL, socket, &event);
	if (err==-1)
	{
		logError("epoll_ctl del", errno) ;
	}
}

void Server::AddSocket(std::unique_ptr<ServerSocket> s)
{
    auto ei = AddSocket(s->Get(), s->IsSecure());
    s->AddEpollInfo(ei);
    m_serverSockets.insert({s->Get(), std::move(s)});
}

EpollInfo* Server::AddSocket (int socket, bool isSecure)
{
    epoll_event event = {0};
    event.data.ptr = (void*)new EpollInfo(SocketState::ACCEPT, socket, isSecure, nullptr);
	event.events = EPOLLIN ;

	int err = epoll_ctl(m_epoll, EPOLL_CTL_ADD, socket, &event);
    if (err==-1)
	{
		logError("epoll_ctl add socket", errno);
		throw NetException("add socket in epoll");
	}

    return (EpollInfo*)event.data.ptr;
}

bool Server::AddClientSocket(int socket, int st, int updateFlag, EpollInfo *ep)
{
    epoll_event event = {0};
    static int count = 0;
    log("allocate AccClient ", count, " socket ", socket);
    count++;

    event.data.ptr = (void*)ep;

    int flag = st;
	event.events = flag | EPOLLONESHOT | EPOLLRDHUP;

    logError("epoll_ctl ", updateFlag==EPOLL_CTL_ADD?" Add ":" Update ", " socket ", socket, " events ", event.events, " event.data.ptr", event.data.ptr );
	int err = epoll_ctl(m_epoll, updateFlag, socket, &event);
    if (err==-1)
	{
		logError("epoll_ctl add non blocksocket ", errno, " socket ", socket, " update ", updateFlag );
        logError("epoll_ctl socket  ", m_epoll);
        return false;
	}
    return true;
}

void Server::UpdateClientSocket(int socket, int st, bool isSecure, SSL* ssl, EpollInfo *ei)
{
    epoll_event event = {0};
    int flag = st;

    event.data.ptr = (void*)ei;
	event.events = flag | EPOLLONESHOT | EPOLLRDHUP;

    logError("epoll_ctl update  socket ", socket, " events ", event.events, " EpollInfo ", (void*)ei  );
	int err = epoll_ctl(m_epoll, EPOLL_CTL_MOD, socket, &event);
    if (err==-1)
	{
		logError("epoll_ctl update non blocksocket ", errno, " socket ", socket, " update"  );
        logError("epoll_ctl socket  ", m_epoll);
	}
}

Server::~Server ()
{
    std::erase_if(m_acceptEpolls, [] (auto& pair)
            {
                delete pair.second;
                return true;
            }
            );

    log("contexts ", m_contexts.size() );
    m_contexts.clear();
    log("contexts ", m_contexts.size() );

    for_each(begin(m_serverSockets), end(m_serverSockets),
            [this] (auto &s)
            {
                DeleteSocket(s.second->Get(), s.second->GetEpoll());
            }
        );
}

