#pragma once
#include "Socket.h"
#include <memory>
#include <functional>
#include <cassert>

struct IOContext
{

    //Type  used in Worker, 
    //Worker reads packet 'get' at the beginning (context Read)
    //then worker writes (context Write); See Worker.cpp
    enum class Type
    {
        ReadBuffer,
        WriteBuffer,
        ProcessBuffer,
        None
    } m_tp;

    //IO  buffer for read
    Buffer m_readbuffer;
    ssize_t m_rsize = 0;

    Buffer m_writebuffer;
    ssize_t m_wsize = 0;

    //socket which reads or writes
    std::shared_ptr<Socket> m_socket;
    //used at the end of completing to update the state of context and socket
    //it changes state of socket in epoll
    std::function<void(int, SocketType)> m_updater;

    bool m_isClose = false;

    IOContext(IOContext::Type tp, std::unique_ptr<Socket> socket, std::function<void(int, SocketType)> f): m_rsize(0), m_wsize(0), m_tp(tp), m_updater(f)
    {
        m_socket = std::move(socket);
    }

    ~IOContext()
    {
        if (m_isClose)
        {
            m_socket->Close();
        }
    }

    IOContext(IOContext &&t)
    {
        m_tp = t.m_tp;
        m_readbuffer = std::move(t.m_readbuffer);
        m_rsize = t.m_rsize;
        
        m_writebuffer = std::move(t.m_writebuffer);
        m_wsize = t.m_wsize;

        m_socket = std::move(t.m_socket);

        m_isClose = std::move(t.m_isClose);

        t.m_tp = Type::None;
        t.m_readbuffer.clear();
        t.m_rsize = 0;

        t.m_writebuffer.clear();
        t.m_wsize = 0;

        t.m_isClose = false;
    }

    IOContext& operator= (IOContext &&r) noexcept
    {
        m_tp = r.m_tp;
        m_readbuffer = std::move(r.m_readbuffer);
        m_rsize = r.m_rsize;

        m_writebuffer = std::move(r.m_writebuffer);
        m_wsize = r.m_wsize;

        m_socket = std::move(r.m_socket);

        m_isClose = std::move(r.m_isClose);

        r.m_tp = Type::None;
        r.m_readbuffer.clear();
        r.m_rsize = 0;

        r.m_writebuffer.clear();
        r.m_wsize = 0;

        r.m_isClose = false;

        return *this;
    }

    IOContext(IOContext &) = delete;
    IOContext& operator= (IOContext &) = delete;

    void SetSocket(std::unique_ptr<Socket> s)
    {
        m_socket = std::move(s);
    }

    auto GetSocket() const
    {
        if (m_socket.get()==nullptr)
        {
            assert(!"STOP GetSocjet");
        }
        return m_socket;
    }

    Buffer& GetRefReadBuffer()
    {
        return m_readbuffer;
    }

    void SetReadSize(ssize_t s)
    {
        m_rsize = s;
    }

    ssize_t GetReadSize() const
    {
        return m_rsize;
    }

    Buffer& GetRefWriteBuffer()
    {
        return m_writebuffer;
    }

    void SetWriteBuffer(Buffer &b)
    {
        swap(m_writebuffer, b);
    }

    void SetWriteSize(ssize_t s)
    {
        m_wsize = s;
    }

    ssize_t GetWriteSize() const
    {
        return m_wsize;
    }

    Type GetType() const
    {
        return m_tp;
    }

    void SetType(IOContext::Type tp) 
    {
        m_tp = tp;
    }
    
    void CloseLater()
    {
        m_isClose = true;
    }

    bool IsClose()
    {
        return m_isClose;
    }
    
    void Update(IOContext::Type contextType, SocketType socketType)
    {
        SetType(contextType);
        m_updater(m_socket->Get(), socketType);
    }
};


