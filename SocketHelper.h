#pragma once

#include "Logger.h"
#include "TLSContext.h"

#include "Socket.h"
#include "ClientSocket.h"
#include "TLSSocket.h"

#include <openssl/ssl.h>
#include <sys/socket.h>
#include <type_traits>
#include <unistd.h>
#include <fcntl.h>
#include <netdb.h>
#include <span>
#include <string>
#include <memory>

class Acceptor 
{

        int m_socket = -1;

    public:

        Acceptor (int masterSocket):m_socket(masterSocket)
        {
        }

        int AcceptSocket() const;

        Acceptor(const Acceptor& a) = delete;
        Acceptor(Acceptor&& a) = delete;
        Acceptor& operator= (const Acceptor&) = delete;
        Acceptor& operator= (Acceptor&&) = delete;
};

template <typename T>
std::tuple<int, ssize_t> Read (Buffer &buffer, size_t s, size_t o, T socket, bool nonBlock, int flags)
{
    buffer.resize(s); //TODO fix it

	int res = 0, offset = o, err = 0;
	do
	{
		offset += res;

        if constexpr( std::is_integral<T>::value )
        {
            res = recv(socket, (void*)&buffer[offset], buffer.size()-offset, flags);
            logError("RECV_READ", buffer.size());
        }
        else
        {
            res = SSL_read((SSL*)socket, (void*)&buffer[offset], buffer.size()-offset);
            logError("SSL_READ", buffer.size());
        }

        if (res>0 && HTTPPacket::IsBlankLine(res, buffer))
        {
		    offset += res;
            res = 0;
            log("stop reading from socket (reason blank line) ");
            break;
        }

        if (nonBlock)
            break;
    }
	while (res>0 && offset<buffer.size());

    if (nonBlock && res>0)
		offset += res;

    if (res<0)
    {
        if constexpr( std::is_integral<T>::value )
            logError(" errno recv '", strerror(errno), "' res (", res, ")");
        else
        {
            //logError("OpenSSL error socket : ", static_cast<int>(socket) );
            int ret = SSL_get_error(socket, res);
            if (ret == SSL_ERROR_SSL)
            {
                unsigned long err_code;
                char err_buf[256];
                while ((err_code = ERR_get_error()) != 0)
                {
                    ERR_error_string_n(err_code, err_buf, sizeof(err_buf));
                    logError("OpenSSL error (1): ", err_buf);
                }
            }

        }

        return std::make_tuple(offset,res);
    }

	buffer.resize (offset);
    return std::make_tuple(offset, res);
}

template <typename T>
std::tuple<int, ssize_t>  Write (std::span<const char> buffer, size_t bsize, size_t o, T socket, bool nonBlock, int flags)
{	
    int res = 0, offset = o;
	do
	{
		offset += res;

        if constexpr( std::is_integral<T>::value )
		    res = send (socket, &buffer[offset], bsize-offset, MSG_NOSIGNAL);
        else
            res = SSL_write(socket, &buffer[offset], buffer.size()-offset);

        if(nonBlock)
            break;
	}
	while ( offset<buffer.size() && res>0);

    if (nonBlock && res>0)
		offset += res;

	if (res<0)
	{
        logError(" error send ", errno, " res ", res );
        if constexpr( std::is_integral<T>::value )
            logError(" socket ", (int)socket );
        return std::make_tuple(offset, res);
	}

    return std::make_tuple(offset, res);
}

int SetNonblock(int fd);
int SetBlock(int fd);


