#include "Worker.h"

#include "ClientSocket.h"
#include "HTTPPacket.h"
#include "Logger.h"
#include "Exceptions.h"
#include "ThreadSafeStack.h"

#include <thread>
#include <iostream>
#include <fstream>
#include <sstream>
#include <format>
#include <unordered_map>
#include <string>
#include <cassert>
#include <stacktrace>

extern "C" {
    void __real___cxa_throw(void* thrown_exception, void* info, void (*dest)(void*));

    void __wrap___cxa_throw(void* thrown_exception, void* info, void (*dest)(void*)) {
        std::cerr << "Exception thrown! Stack trace:\n"
                  << std::stacktrace::current() << "\n";
        __real___cxa_throw(thrown_exception, info, dest);
    }
}

namespace Commander
{
    std::unordered_map<std::string, std::string> cache;

    Buffer CreateRespond(const Packet &packet, const std::string &directory)
    { 
        using namespace std;

        Buffer message; 
        string path = packet.GetPath();

        //check path 
        if (path.size()>100)
        {
            message = HTTPResponses::Create400();
            return message;
        }
        if (path=="..")
        {
            message = HTTPResponses::Create404();
            return message;
        }

        if (path!="/" && path.size()>1)
        {
            string fullPath = directory + path;

            auto contentType = FileHelper::GetContentType(fullPath);

            auto t = cache.find(fullPath);
            string body;
            if (t==end(cache))
            {
                fstream file (fullPath.c_str(), std::fstream::in);
                if (!file)
                {
                    message = HTTPResponses::Create404();
                    return message;
                }

                log("Open ' ", fullPath, "' ");
                std::stringstream s;
                s << file.rdbuf();
                body = s.str();

                cache.insert({fullPath, body});
            }
            else
            {
                body = t->second;
            }

            Packet::Connection connection = packet.GetConnection();
            bool isKA = connection==Packet::Connection::KeepAlive ?true:false;

            message = HTTPResponses::Create200(body, contentType, isKA);
        }
        else
        {
            message = HTTPResponses::Create404();
        }


        return message;
    }

    bool ProcessGET (auto &socket, const Packet &packet, const std::string &directory)
    { 
        using namespace std;

        string path = packet.GetPath();
        //check path 
        if (path.size()>100)
        {
            Buffer message = HTTPResponses::Create400();
            socket->WritePacket (message);
            return false;
        }
        if (path=="..")
        {
            Buffer message = HTTPResponses::Create404();
            socket->WritePacket (message);

            return false;
        }

        string fullPath = directory + path;

        auto contentType = FileHelper::GetContentType(fullPath);

        fstream file (fullPath.c_str(), std::fstream::in);
        if (!file)
        {
            Buffer message = HTTPResponses::Create404();
            socket->WritePacket (message);
            return false;
        }

        log("Open ' ", fullPath, "' ");
        stringstream body;
        body << file.rdbuf();

        bool isKA = false;
        Packet::Connection connection = packet.GetConnection();
        if (connection==Packet::Connection::KeepAlive)
        {
            logError("Packet contains keep-alive");
            isKA=true;
        }
        else
        if (connection==Packet::Connection::Close)
        {
            logError("Packet contains close connection");
            isKA=false;
        }
        else
        {
            logError("Packet contains connection empty");
            isKA=false;
        }

        Buffer message = HTTPResponses::Create200(body.str(), contentType, isKA);
        logError(message);
        int result = socket->WritePacket (message);
        if (result<=0)
        { 
            Buffer bufferError = HTTPResponses::Create404();
            socket->WritePacket (bufferError);

            logError("Error of send response");
            return false;
        }

        return true;
    }
}

void Worker (std::stop_token st, const ThreadSafeStack& stack, const std::string& directory)
{	
	try
	{

        using namespace std;
        do
        {
            //std::cout << "get context" << std::endl;
            auto context = stack.GetContext(st);

            if (!context)
            {
                auto err = context.error();
                if (err==ThreadStackErr::TIMEOUT)
                    continue;
                else
                {
                    log("Close thread");
                    break;
                }
            }

            auto socket = (*context)->GetSocket();
            if (socket==nullptr)
                continue;

            socket->SetTimeout();
            bool isKA = true;
            while (isKA && !st.stop_requested()){

                stringstream ss;
                ss << std::this_thread::get_id();
                log("Thread id ", ss.str());

                if (!socket->IsAlive())
                {
                    logError("Socket is not alive");
                    break;
                }


                Buffer buffer;
                auto [size, result] = socket->ReadPacket(buffer, MaxBufferSize, 0);
                if (result<0)
                {
                    if (result<0 && errno==EAGAIN)
                    {
                        logError("We get EAGAIN on READ ");
                    }
                    
                    logError("Error result of read packet ",result);
                    break;
                }

                Packet packet = HTTPPacket::Parse(buffer);
                isKA = packet.GetConnection()==Packet::Connection::Close ? false : true;
                if (packet.IsGETMethod())
                {
                    auto respond = Commander::CreateRespond (packet, directory);
                    auto [size, result]  = socket->WritePacket(respond, respond.size(), 0);
                    if (result<0)
                    {
                        if (result<0 && errno==EAGAIN)
                        {
                            logError("We get EAGAIN on WRITE ");
                        }   
                    
                        logError("Error result of write packet ",result);
                        break;
                    }

                }
            }

            log("Connection: Close");

        }
        while(!st.stop_requested());

	}
	catch (const std::exception& e)
	{
		WriteLog (e.what());
	}
	catch (...)
	{
		WriteLog ("Thread exception");
	}

}


void Worker2 (std::stop_token st, const ThreadSafeStack& stack, const std::string& directory)
{
	try
	{
        using namespace std;
        do
        {
            auto ctx = stack.GetContext(st);
            if (!ctx)
            {
                auto err = ctx.error();
                continue;
            }

            auto& context = *ctx;
            auto socket = context->GetSocket();
            if (socket==nullptr)
            {
                context->CloseLater("Context empty");
                continue;
            }

            stringstream ss;
            ss << std::this_thread::get_id();
            log("Thread id ", ss.str());

            if (!socket->IsAlive())
            {
                context->CloseLater("Socket is not Alive");
                logError("Socket is not alive");
                continue;
            }

            switch(context->GetType())
            {
                case IOContext::Type::ReadBuffer:
                {
                    int poffset = context->GetReadSize();
                    auto [offsetr, res] = socket->ReadPacket(context->GetRefReadBuffer(), MaxBufferSize, poffset);
                    if (res<0)
                    {
                        if (errno==EAGAIN || errno==EWOULDBLOCK)
                        {
                            context->Update(IOContext::Type::ReadBuffer, SocketType::Read);
                            break;
                        }

                        context->CloseLater("socket read error");
                        logError ("exit breakout res<0");
                    }
                    else
                    {
                        if (context->GetRefReadBuffer().empty())
                        {
                            context->CloseLater("buffer empty");
                            continue;
                        }
                        else
                        {
                            if (!HTTPPacket::IsBlankLine(offsetr, context->GetRefReadBuffer()))
                            {
                                log ("CONTINUE READ ");
                                context->SetReadSize(offsetr+context->GetReadSize()+res);
                                context->Update(IOContext::Type::ReadBuffer, SocketType::Read);
                            }
                            else
                            {
                                Packet packet = HTTPPacket::Parse(context->GetRefReadBuffer());
                                auto typeConnection = packet.GetConnection();
                                if (typeConnection!=Packet::Connection::KeepAlive)
                                {
                                    log("close socket Later (field close, or empty field connection)");
                                    context->CloseLater("packet not keep alive");//!!!after write
                                }
                                //else we have keep alive

                                if (packet.IsGETMethod())
                                {
                                    auto respond = Commander::CreateRespond (packet, directory);
                                    context->SetWriteSize(respond.size());
                                    context->SetWriteBuffer(respond);
                                }
                                else
                                {
                                    logError("close socket method GET absent in packet");
                                    context->CloseLater("bad packet");
                                    continue;
                                }

                                context->Update(IOContext::Type::WriteBuffer, SocketType::Read);
                          }
                        }

                   }
                }
                case IOContext::Type::WriteBuffer:
                {
                    size_t offset = context->GetRefWriteBuffer().size() - context->GetWriteSize();
                    //log("send buffer size ",  context->GetWriteSize(), " offset ", offset);
                    auto [offsetw, result]  = socket->WritePacket(context->GetRefWriteBuffer(), context->GetWriteSize(), offset );
                    if (result<0)
                    {
                        if (errno==EAGAIN || errno==EWOULDBLOCK)
                        {
                            context->Update(IOContext::Type::WriteBuffer, SocketType::Write);
                        }
                        else
                        {
                            logError("close socket error of write");
                            context->CloseLater("send error socket");
                        }
                    }
                    else
                    {
                        int size = context->GetWriteSize();
                        if (result==0 && size>0)
                        {
                            context->Update(IOContext::Type::WriteBuffer, SocketType::Write);
                            break;
                        }
                        else
                        if (size<context->GetRefWriteBuffer().size())
                        {
                            context->SetWriteSize(size - offsetw + result);
                            context->Update(IOContext::Type::WriteBuffer, SocketType::Write);
                            continue;
                        }
                    }
                    log ("send responce succesfully offset ", offsetw, ", ", result);
                    context->Update(IOContext::Type::ReadBuffer, SocketType::Read);
                    if (context->IsCloseLater())
                    {
                        context->CloseSocket();
                    }
                }
            }

            log("return socket in epoll");

        }
        while(!st.stop_requested());

	}
	catch (const std::exception& e)
	{
		logError (std::stacktrace::current());
		logError (e.what());
	}
	catch (...)
	{
		logError (std::stacktrace::current());
		WriteLog ("Thread exception ... :)");
        throw;
	}

	WriteLog ("EXT Thread");
}
