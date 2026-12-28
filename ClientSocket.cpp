#include "ClientSocket.h"

#include <vector>
#include <iostream>

#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/times.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>

#include <stdio.h>

#include "Logger.h"
#include "HTTPPacket.h"
#include "SocketHelper.h"

using namespace std;


ClientSocket::ClientSocket (int socket):m_socket(socket)
{
        log("SOCKET (", m_socket,")");
        //todo 
        int flag = 1;
        setsockopt(m_socket, IPPROTO_TCP, TCP_NODELAY, &flag, sizeof(flag));
}

void ClientSocket::SetTimeout ()
{ 
    timeval timeout = {0};
    timeout.tv_sec  = 5; 
    timeout.tv_usec = 0;
    setsockopt(m_socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(m_socket, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
}

bool ClientSocket::Connect(const std::string& ip, int port)
{
    struct sockaddr_in addr = {0};

    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = inet_addr(ip.c_str());

    socklen_t addrlen = sizeof(addr);

    int r = connect (m_socket, (sockaddr*)&addr, addrlen);
    if (r<0)
    {
        logError(" error connection ", r);
        return false;
    }
    return true;
}

bool ClientSocket::IsAlive() const 
{
    fd_set sockets;
    FD_ZERO(&sockets);
    FD_SET(m_socket, &sockets);

    struct timeval  tv={1, 0};
    int r = select(m_socket+1, &sockets, NULL, NULL, &tv);
    return r>0;
}

std::tuple<int, ssize_t> ClientSocket::ReadPacket(Buffer& buffer, size_t size, size_t offset) const
{
    return Read (buffer, size, offset, m_socket, m_isNonBlock, MSG_NOSIGNAL);
}

std::tuple<int, ssize_t> ClientSocket::WritePacket (const Buffer& buffer, size_t size, size_t offset) const 
{
    return Write(buffer, size, offset, m_socket, m_isNonBlock, MSG_NOSIGNAL);
}

void ClientSocket::Close(int retCode)
{
	if (m_socket!=-1)
	{
		log( "Client Socket Closed (", m_socket,") " );
	    shutdown(m_socket, SHUT_RDWR);
		close(m_socket);
		m_socket = -1;
	}
}

ClientSocket::~ClientSocket ()
{
        Close(0);
}

