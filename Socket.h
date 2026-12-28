#pragma once 
#include <tuple>

#include "Buffer.h"
#include "EpollInfo.h"

class Socket
{
    public:
    
        virtual std::tuple<int, ssize_t> ReadPacket(Buffer& packet, size_t size, size_t offset) const = 0;
		virtual std::tuple<int, ssize_t>  WritePacket (const Buffer& packet, size_t size, size_t offset) const = 0;
        virtual void SetTimeout() = 0;
        virtual bool IsAlive() const = 0;
        virtual int Get() const = 0;
        virtual SSLPtr GetSSL() const = 0;
        virtual void Close(int retCode) = 0;

        virtual ~Socket() {}
};


