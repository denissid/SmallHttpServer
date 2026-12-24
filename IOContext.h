#pragma once
#include <openssl/ssl.h>
#include <memory>
#include <functional>
#include <cassert>

#include "Logger.h"
#include "Socket.h"
#include "EpollInfo.h"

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
    std::function<void(int, int, bool, SSL*, EpollInfo*)> m_updater;
    //delete socket from epoll
    std::function<void(int, EpollInfo*)> m_del;

    std::atomic_flag m_isClose { false };

    bool m_closeLater = false;
    std::string mReason;

    EpollInfo *m_EpollInfo = nullptr;

    IOContext(IOContext::Type tp, std::unique_ptr<Socket> socket, std::function<void(int, int, bool, SSL*, EpollInfo*)> f, std::function<void(int, EpollInfo*)> del, EpollInfo* ei)
        : m_rsize(0), m_wsize(0), m_tp(tp), m_updater(f), m_del(del), m_EpollInfo(ei)
    {
        m_socket = std::move(socket);
    }

    ~IOContext()
    {
        if (m_socket->Get()>=0)
        {
            m_del(m_socket->Get(), m_EpollInfo); //send to epoll to close socket
            m_socket->Close();

        }

        DeleteEpollInfo();
    }

    IOContext(IOContext &&t) = delete;
    IOContext& operator= (IOContext &&r) noexcept = delete;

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
            assert(!"STOP GetSocket");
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
    
    void CloseSocket()
    {
        if (m_socket->Get()>=0)
        {
            m_del(m_socket->Get(), m_EpollInfo); //send to epoll to close socket
            m_socket->Close();
        }
        m_isClose.test_and_set(std::memory_order_release);
    }

    void CloseContext()
    {
        m_isClose.test_and_set(std::memory_order_release);
    }

    std::string GetReason() const
    {
        return mReason;
    }

    bool IsCloseContext()
    {
        return m_isClose.test(std::memory_order_acquire);
    }

    void CloseSocketLater(const std::string& reason)
    {
        mReason = reason;
        m_closeLater = true;
    }

    bool IsCloseLater()
    {
        return m_closeLater;
    }
    
    void Update(IOContext::Type contextType, int socketType)
    {
        SetType(contextType);
        void* ssl = m_socket->GetSSL();
        if (ssl)
            m_updater(m_socket->Get(), socketType, true, (SSL*)ssl, m_EpollInfo);
        else
            m_updater(m_socket->Get(), socketType, false, nullptr, m_EpollInfo);
    }

    private:
    void DeleteEpollInfo() 
    {
        if (m_EpollInfo!=nullptr)
        {
            delete m_EpollInfo;
            m_EpollInfo = nullptr;
        }
    }
};


