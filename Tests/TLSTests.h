#include "TLSContext.h"
#include "TLSSocket.h"
#include "ServerSocket.h"
#include "ClientSocket.h"
#include "HTTPPacket.h"
#include "Server.h"

#include <iostream>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>

#include <unistd.h>
#include <thread>
#include <atomic>
#include <stop_token>


void TestTLSCreating()
{
    {
        TLSContext tls(true);
    }
    {
        TLSContext tls(false);
    }

}


static void StartTLSServer()
{ 
    TLSContext context(true);
    Server server;
   
    auto ssocket = std::make_unique <ServerSocket> ("127.0.0.1", "ip4", 
                    8080, false, true);
    server.AddSocket(std::move(ssocket));

    ThreadSafeStack stack;
    std::stop_token st;
    log("add client to stack (server)");
    server.AddClients(st, stack, true);
    log("get context (server) ");
    auto r = stack.GetContext(st);
    if (!r)
        assert(!"context error");
    auto ctx = *r;
    log("get socket (server)");
    auto tls = ctx->GetSocket();

    Buffer packet;
    auto [size, result] = tls->ReadPacket(packet, MaxBufferSize, 0);
    if (result<0)
    {
        perror ("Readpacket ");
        std::cout << "error packet read (server) " << result << std::endl;
    }

     std::cout << "server read packet " << packet.size() << " " << std::endl;

    auto [size1, result1] = tls->WritePacket(packet, packet.size(), 0 );
    if (result1<0)
    {
        perror ("Writepacket ");
        std::cout << "error packet write (server) " << result1 << std::endl;
    }
    std::cout << "server  write packet "<< size1 <<" packet size " << packet.size() <<std::endl;
    sleep(3);
}

void TestTLSSndRcv()
{
    std::thread thr (StartTLSServer);

    sleep(5);
    
    TLSContext context(false); 

    int s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    ClientSocket clientSocket(s); 

    if (clientSocket.Connect("127.0.0.1", 8080)==false)
    {
        std::cout << "Error connection" << std::endl;
        return;
    }

    TLSSocket tls(s, &context);
    if (!tls.Connect( "127.0.0.1" ))
    {
        std::cout << "Error tls connection" << std::endl;
        assert(!"Error tls connection");
    }

    Buffer packetGet = HTTPRequest::CreateGET("127.0.0.1", "8080");
    auto [size,result1] = tls.WritePacket(packetGet, packetGet.size(), 0);
    if (result1<0)
    {
        perror ("Writepacket ");
        std::cout << "error packet write(client) " << result1 << std::endl;
    }
    std::cout << "client write packet " << size << " packet size "<< packetGet.size()<<std::endl;

    Buffer packet;
    std::cout << "client read packet " <<std::endl;
    auto [_, result] = tls.ReadPacket(packet, MaxBufferSize, 0);
    if (result<0)
    {
        if (errno==EAGAIN)
        {
            logError("ReadPacket EAGAIN ");
        }

        perror ("Readpacket ");
        std::cout << "error packet read(client) " << result << std::endl;
     }

    thr.join();
    std::cout <<"loaded '"<< packet <<"'"<< result << std::endl;
    assert (packet==packetGet); 

}

void TestTLSRcv()
{ 
 
    //int s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    //ClientSocket cSocket(s);

    //cSocket.Connect ("127.0.0.1", 2000);
    //cSocket.SetTimeout();
 //   cSocket.


 
    /*TLSSocket tls;

    tls.setSocket();
    tls.accept();

    tls.read();*/
}
