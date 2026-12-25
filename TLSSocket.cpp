#include "TLSSocket.h"

TLSSocket::TLSSocket(int socket, TLSContext *context): m_socket(socket), m_context(context)
{
    m_ssl = std::make_shared<SSLWrapper>(socket, context);
}

TLSSocket::TLSSocket(int socket, SSLPtr ssl): m_socket(socket), m_ssl(ssl)
{
}

TLSSocket::~TLSSocket()
{
    Close();
}

void TLSSocket::Close()
{
    shutdown();

    if (m_ssl)
    {
        m_ssl->Release();
    }

    if (m_socket>=0)
    {
        close(m_socket);
        m_socket=-1;
    }
}

bool TLSSocket::Connect(const std::string &hostname)
{
    if (m_ssl==nullptr)
    {
        return false;
    }
    return m_ssl->Connect(hostname);
}

void TLSSocket::SetTimeout ()
{ 
    timeval timeout = {0};
    timeout.tv_sec  = 5; 
    timeout.tv_usec = 0;
    setsockopt(m_socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(m_socket, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
}

bool TLSSocket::IsAlive() const 
{
    fd_set sockets;
    FD_ZERO(&sockets);
    FD_SET(m_socket, &sockets);

    struct timeval  tv={5, 0};
    int r = select(m_socket+1, &sockets, NULL, NULL, &tv);
    return r>0;
}
/*
bool TLSSocket::Accept() 
{ 
    if (m_ssl==nullptr)
        CreateSSL(m_socket, m_context);

    if (SSL_accept(m_ssl)<=0)
    {
        logError ("Error SSL accept");
        ERR_print_errors_fp(stderr);
        SSL_free(m_ssl);
        m_ssl = nullptr;

        return false;
    }

    std::cout << "Using " << SSL_get_cipher(m_ssl) << std::endl;
    return true;
}*/

std::tuple<int, ssize_t> TLSSocket::ReadPacket (Buffer& buffer, size_t size, size_t offset) const
{
    return Read (buffer, size, offset, m_ssl, true, 0);
}

 std::tuple<int, ssize_t> TLSSocket::WritePacket(const Buffer& buffer, size_t size, size_t offset) const
{
    return Write(buffer, size, offset, m_ssl, true,0);
}

void TLSSocket::shutdown()
{
    if (m_ssl!=nullptr &&  m_ssl->IsInitFinished())
        m_ssl->Shutdown();
}

SSL* TLSSocket::CreateSSL(int socket, TLSContext *context)
{ 
    SSL* ssl = SSL_new(context->Get());
    if(!ssl)
    {
        std::cout << "Error SSL_new" << std::endl;
        close(socket);
        return nullptr;
    }

    if (SSL_set_fd(ssl, socket)==0)
    {
        SSL_free(ssl);
        ssl = nullptr;
        close(socket);
    }

    return ssl;
}

