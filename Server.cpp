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

    static auto deleteCallback = [this](int i) {
     DeleteSocket(i);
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
            int socket = ei->m_socket;

            logError("socket ", socket);
            if (ei->m_socketState==SocketState::INTERRUPT)
            {
                logError("INTERRUPTION ");
                uint64_t val=0;
                read(m_wake_fd, &val, sizeof(val));
                log("epoll_wait interrupted via eventfd!");
                delete ei;

                return;
            }
            else
            if (ei->m_socketState==SocketState::ACCEPT)
            {
                logError("accept ");

                Acceptor acceptor(socket);
                int acceptSocket  = acceptor.AcceptSocket();
                if (acceptSocket<0)
                {
                    countEvents = 0;
                    logError("client socket return error ", std::strerror(errno), " client socket {", socket,"} " );
                    throw NetException("acceptor return error ");
                }

                if (!ei->m_isSecure)
                {
                    logError("accept not secure i= ", i," n= ", countEvents);
                    SetNonblock(acceptSocket);
                    AddClientSocket(acceptSocket, EPOLLIN, EPOLL_CTL_ADD, SocketState::CLIENT, false);
                }
                else
                {
                   int res = SSLAccept(EPOLL_CTL_ADD, ei, acceptSocket, &m_tlsContext);
                   if (res)
                        AddClientSocket(socket, EPOLLIN, EPOLL_CTL_MOD, SocketState::CLIENT, true, ei->m_ssl );
                }
            }
            else
            if (ei->m_socketState==SocketState::ACCEPT_SSL)
            {
                int res = SSLAccept(EPOLL_CTL_MOD, ei, socket, &m_tlsContext);
                if (res)
                {
                    std::cout << "Using cipher" << SSL_get_cipher(ei->m_ssl) << std::endl;
                    AddClientSocket(socket, EPOLLIN, EPOLL_CTL_MOD, SocketState::CLIENT, true, ei->m_ssl );
                }
            }
            else
            if (ei->m_socketState==SocketState::CLIENT)
            {
                auto s = m_contexts.find(socket);
                if (s==end(m_contexts))
                {

                    unique_ptr<Socket> usocket;

                    if (!ei->m_isSecure)
                    {
                        log("Create client socket and context ");
                        usocket = std::make_unique<ClientSocket>(socket);
                    }
                    else
                    {
                        log("Create client secure socket and context ");
                        auto ssl = ei->m_ssl;
                        usocket = std::make_unique<TLSSocket>(socket, ssl);
                    }

                    auto context = std::make_shared<IOContext>  (IOContext::Type::ReadBuffer, std::move(usocket), updateCallback, deleteCallback, (EpollInfo*)Events[i].data.ptr);
                    auto r = m_contexts.insert( std::make_pair<int, std::shared_ptr<IOContext> > (context->GetSocket()->Get(), std::move(context)) );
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

bool Server::SSLAccept(int addFlag, EpollInfo *eInfo, int acceptSocket, TLSContext *context)
{
    SSL* ssl = nullptr;
    if (eInfo->m_ssl==nullptr)
    {
        log("create SSL ");
        ssl = TLSSocket::CreateSSL(acceptSocket, context);
    }
    else
        ssl = eInfo->m_ssl;

    log("SSL accept ");
    SetNonblock(acceptSocket);

    int rets = SSL_accept(ssl);
    if (rets<=0)
    {
        logError ("Error SSL accept" ,rets);
        int ret = SSL_get_error(ssl, rets);
        if (ret==SSL_ERROR_WANT_READ || ret==SSL_ERROR_WANT_WRITE)
        {
            int rwflag = ret==SSL_ERROR_WANT_READ ? EPOLLIN : EPOLLOUT;

            AddClientSocket(acceptSocket, rwflag, addFlag, SocketState::ACCEPT_SSL, true, ssl);
            return false;
        }
        else
        {
            logError ("Error SSL_get_error" ,ret);
            ERR_print_errors_fp(stderr);
            logError ("free ssl");
            SSL_free(ssl);
            ssl = nullptr;
            return false;
        }
    }
    return true;
}


void Server::DeleteSocket (int socket)
{
    if (socket<0)
        return;

    logError("del socket fromt epoll", socket) ;
    epoll_event event = {0};
	event.data.fd = socket;

	int err = epoll_ctl(m_epoll, EPOLL_CTL_DEL, socket, &event);

	if (err==-1)
	{
		logError("epoll_ctl del", errno) ;
	}
}

void Server::AddSocket(std::unique_ptr<ServerSocket> s)
{
    AddSocket(s->Get(), s->IsSecure());
    m_serverSockets.insert({s->Get(), std::move(s)});
}

void Server::AddSocket (int socket, bool isSecure)
{
    epoll_event event = {0};
    event.data.ptr = (void*)new EpollInfo(SocketState::ACCEPT, socket, isSecure, nullptr);
	event.events = EPOLLIN;

	int err = epoll_ctl(m_epoll, EPOLL_CTL_ADD, socket, &event);
    if (err==-1)
	{
		logError("epoll_ctl add socket", errno);
		throw NetException("add socket in epoll");
	}
}

void Server::AddClientSocket(int socket, int st, int updateFlag, SocketState nextState, bool secure, SSL* ssl, EpollInfo *ei)
{
    epoll_event event = {0};
    EpollInfo *ci = new EpollInfo(nextState, socket, secure, ssl);
    event.data.ptr = (void*)ci;

    int flag = st;

	event.events = flag | EPOLLONESHOT | EPOLLRDHUP;

    logError("epoll_ctl udate ", updateFlag, " socket ", socket, " events ", event.events, "is secure", secure, " event.data.ptr", event.data.ptr );
	int err = epoll_ctl(m_epoll, updateFlag, socket, &event);
	//int err = epoll_ctl(m_epoll, isUpdate ? EPOLL_CTL_MOD : EPOLL_CTL_ADD, socket, &event);
    if (err==-1)
	{
		logError("epoll_ctl add non blocksocket ", errno, " socket ", socket, " update ", updateFlag );
        logError("epoll_ctl socket  ", m_epoll);
	}
}

void Server::UpdateClientSocket(int socket, int st, bool isSecure, SSL* ssl, EpollInfo *ei)
{
    epoll_event event = {0};
    int flag = st;

    EpollInfo *currentEpollInfo = nullptr;
    if (ei==nullptr)
        currentEpollInfo = new EpollInfo(SocketState::CLIENT, socket, isSecure, ssl);
    else
        currentEpollInfo = ei;

    event.data.ptr = (void*)currentEpollInfo;
	event.events = flag | EPOLLONESHOT | EPOLLRDHUP;

    logError("epoll_ctl update  socket ", socket, " events ", event.events  );
	int err = epoll_ctl(m_epoll, EPOLL_CTL_MOD, socket, &event);
	//int err = epoll_ctl(m_epoll, isUpdate ? EPOLL_CTL_MOD : EPOLL_CTL_ADD, socket, &event);
    if (err==-1)
	{
		logError("epoll_ctl add non blocksocket ", errno, " socket ", socket, " update"  );
        logError("epoll_ctl socket  ", m_epoll);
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

