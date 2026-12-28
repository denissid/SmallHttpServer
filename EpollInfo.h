#pragma once
#include <openssl/ssl.h>
#include <memory>

#include "TLSContext.h"
#include "Logger.h"

enum class SocketState
{
    ACCEPT,
    ACCEPT_SSL,
    CLIENT,
    INTERRUPT
};

enum class SSLResult
{
    CONTINUE_READ,
    CONTINUE_WRITE,
    ERROR,
    READY
};

class SSLWrapper
{
        SSL* m_ssl = nullptr;

    public:
        SSLWrapper(int socket, TLSContext *tls)
        { 
            m_ssl = SSL_new(tls->Get());
            if(!m_ssl)
            {
                close(socket);
                throw std::runtime_error("Error SSL_new");
            }

            if (SSL_set_fd(m_ssl, socket)==0)
            {
                SSL_free(m_ssl);
                m_ssl = nullptr;
                close(socket);
                throw std::runtime_error("Error SSL_set_fd");
            }
        }

        SSL* Get() const
        {
            return m_ssl;
        }

        void Release()
        {
            if (m_ssl!=nullptr)
            {
                SSL_free(m_ssl);
                m_ssl = nullptr;
            }
        }
        
        void Shutdown()
        {
            SSL_shutdown(m_ssl);
        }

        bool IsInitFinished() const
        {
            return SSL_is_init_finished(m_ssl);
        }

        ~SSLWrapper()
        {
           Release(); 
        }

        SSLResult SSLAccept()
        {
            log("SSL accept ");

            int rets = SSL_accept(m_ssl);
            if (rets<=0)
            {
                logError ("Error SSL accept" ,rets);
                int ret = SSL_get_error(m_ssl, rets);
                if (ret==SSL_ERROR_WANT_READ || ret==SSL_ERROR_WANT_WRITE)
                {
                    logError ("Error SSL_get_error ", ret==SSL_ERROR_WANT_READ ? " ERROR_WANT_READ": ret==SSL_ERROR_WANT_WRITE ? "ERROR_WANT_WRITE": std::to_string(ret) );
                    return ret==SSL_ERROR_WANT_READ ? SSLResult::CONTINUE_READ : SSLResult::CONTINUE_WRITE;
                }
                else
                {
                    ERR_get_error();
                    logError ("Error SSL_get_error" ,ret);
                    return SSLResult::ERROR;
                }
            }
            return SSLResult::READY;
        }

        bool Connect(const std::string &hostname)
        {
                if (m_ssl==nullptr)
                {
                    std::cout << "Error creating m_ssl ";
                    return false;
                }

                if (SSL_set_tlsext_host_name(m_ssl, hostname.c_str())!=1)
                {
                    std::cout << "Error hostname " << hostname << " '";
                    ERR_print_errors_fp(stderr);
                    std::cout << "' <-- " << std::endl;
                    return false;
                }

                if (SSL_connect(m_ssl)==-1)
                {
                    ERR_print_errors_fp(stderr);
                    std::cout << "Error ssl Connect " << std::endl;
                    return false;
                }

                std::cout << "Using " << SSL_get_cipher(m_ssl) << std::endl;

                X509 *cert = SSL_get_peer_certificate(m_ssl);
                if (!cert)
                {
                    std::cout << "ssl peer certificate failed" << std::endl;
                    return false;
                }

                char* tmp = nullptr;
                if ((tmp=X509_NAME_oneline(X509_get_subject_name(cert), 0, 0)))
                {
                    std::cout << "subj" <<tmp << std::endl;
                    OPENSSL_free(tmp);
                }

                if ((tmp=X509_NAME_oneline(X509_get_issuer_name(cert), 0, 0)))
                {
                    std::cout << "issuer" << tmp << std::endl;
                    OPENSSL_free(tmp);
                }

                X509_free(cert);

                return true;
        }

        void PrintError(int result)
        {
            int ret = SSL_get_error(m_ssl, result);
            if (ret == SSL_ERROR_SSL)
            {
                unsigned long err_code = 0;
                char err_buf[256];
                while ((err_code = ERR_get_error()) != 0)
                {
                    ERR_error_string_n(err_code, err_buf, sizeof(err_buf));
                    logError("OpenSSL error (1): ", err_buf);
                }
            }

        }

        SSLWrapper(const SSLWrapper&)=delete;
        SSLWrapper& operator= (SSLWrapper&)=delete;

        SSLWrapper(SSLWrapper&&)=delete;
        SSLWrapper& operator= (SSLWrapper&&)=delete;
};

using SSLPtr = std::shared_ptr<SSLWrapper>;

class EpollInfo
{
        SocketState m_socketState;
        int m_socket = -1;
        bool m_isSecure = false;
        SSLPtr m_ssl = nullptr;

    public:

    EpollInfo(SocketState st, int socket, bool isSecure, SSLPtr ssl):
        m_socketState(st), m_socket(socket), m_isSecure(isSecure), m_ssl(ssl)
    {
    }

    SocketState GetState() const
    {
        return m_socketState;
    }

    void Set(SocketState st)
    {
        m_socketState = st;
    }

    int GetSocket() const
    {
        return m_socket;
    }

    bool IsSecure() const
    {
        return m_isSecure;
    }

    void CoutMessage() const
    {
        std::cout << "Using cipher" << SSL_get_cipher(m_ssl->Get()) << std::endl;
    }

    SSLPtr GetSSL()const
    {
        return m_ssl;
    }

    ~EpollInfo()
    {
    }
};


