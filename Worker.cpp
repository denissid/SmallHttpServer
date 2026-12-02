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
#include <cassert>

namespace Commander
{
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

        string fullPath = directory + path;

        auto contentType = FileHelper::GetContentType(fullPath);

        fstream file (fullPath.c_str(), std::fstream::in);
        if (!file)
        {
            message = HTTPResponses::Create404();
            return message;
        }

        log("Open ' ", fullPath, "' ");
        stringstream body;
        body << file.rdbuf();

        Packet::Connection connection = packet.GetConnection();
        if (connection==Packet::Connection::KeepAlive)
        {
            logError("Packet contains keep-alive");
        }
        else
        if (connection==Packet::Connection::Close)
        {
            logError("Packet contains close connection");
        }
        else
        {
            logError("Packet contains connection empty");
        }

        message = HTTPResponses::Create200(body.str(), contentType, true);
        //logError(message);

        return message;

        /*int result = socket->WritePacket (message);
        if (result<=0)
        { 
            Buffer bufferError = HTTPResponses::Create404();
            socket->WritePacket (bufferError);

            logError("Error of send response");
            return false;
        }

        return true;
        */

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

        Packet::Connection connection = packet.GetConnection();
        if (connection==Packet::Connection::KeepAlive)
        {
            logError("Packet contains keep-alive");
        }
        else
        if (connection==Packet::Connection::Close)
        {
            logError("Packet contains close connection");
        }
        else
        {
            logError("Packet contains connection empty");
        }

        Buffer message = HTTPResponses::Create200(body.str(), contentType, true);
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
                continue;
            }

            stringstream ss;
            ss << std::this_thread::get_id();
            log("Thread id ", ss.str());

            if (!socket->IsAlive())
            {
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
                        logError ("exit breakout res<0");
                    }
                    else
                    if (res==0)
                    {
                        if (offsetr==0)
                        {
                            log("break");
                            continue;
                        }

                        logError ("End reading");
                        logError ("Change type of context");

                        if (!context->GetRefReadBuffer().empty())
                        {
                            context->SetReadSize(offsetr+context->GetReadSize()+res);
                            context->Update(IOContext::Type::ProcessBuffer, SocketType::Read);
                        }
                        else
                        {
                            //empty buffer try read once again
                            context->Update(IOContext::Type::ReadBuffer, SocketType::Read);
                        }
                   }
                   else
                   if (errno==EAGAIN)
                   {
                      //  std::cout << "EAGAIN download" << context->GetRefReadBuffer() << std::endl;

                        context->SetReadSize(offsetr+context->GetReadSize()+res);
                        context->Update(IOContext::Type::ReadBuffer, SocketType::Read);
                   }
                }
                case IOContext::Type::ProcessBuffer:
                { 
                    if (!context->GetRefReadBuffer().empty())
                    {
                        Packet packet = HTTPPacket::Parse(context->GetRefReadBuffer());
                        auto typeConnection = packet.GetConnection();
                        if (typeConnection==Packet::Connection::Close ||
                            typeConnection==Packet::Connection::Empty)
                        {
                            context->CloseLater();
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
                            context->CloseLater();
                            logError("Get method wasn't found packet is corrupted");
                            continue;
                        }

                        context->Update(IOContext::Type::WriteBuffer, SocketType::Read);
                    }
                }
                case IOContext::Type::WriteBuffer:
                {
                    size_t offset = context->GetRefWriteBuffer().size() - context->GetWriteSize();
                    auto [offsetw, result]  = socket->WritePacket(context->GetRefWriteBuffer(), context->GetWriteSize(), offset );

                    if (result<0)
                    {
                        perror("Error of write");
                    }
                    else
                    if (errno==EAGAIN)
                    {
                        int size = context->GetWriteSize();
                        context->SetWriteSize(size - offsetw + result);
                        context->Update(IOContext::Type::WriteBuffer, SocketType::Write);
                    }
                    else
                    {
                        context->Update(IOContext::Type::ReadBuffer, SocketType::Read);
                        log ("send responce succesfully offset ", offsetw, ", ", result);
                    }
                }
            }

            log("return socket in epoll");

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

	WriteLog ("EXT Thread");
}
