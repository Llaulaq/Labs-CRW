#include <iostream>
#include <string>
#include <WS2tcpip.h>
#pragma comment (lib, "ws2_32.lib")

using namespace std;

int main()
{
    WSADATA wsData;
    WORD ver = MAKEWORD(2, 2);

    int wsOk = WSAStartup(ver, &wsData);
    if (wsOk != 0)
    {
        cerr << "Can't Initialize winsock! Quitting" << endl;
        return 1;
    }

    // SOCK_STREAM - сокет с установкой соединения (TCP), вместо SOCK_DGRAM из UDP
    SOCKET listening = socket(AF_INET, SOCK_STREAM, 0);
    if (listening == INVALID_SOCKET)
    {
        cerr << "Can't create a socket! Quitting" << endl;
        return 1;
    }

    sockaddr_in hint;
    hint.sin_family = AF_INET;
    hint.sin_port = htons(54000);
    hint.sin_addr.S_un.S_addr = INADDR_ANY;

    bind(listening, (sockaddr*)&hint, sizeof(hint));

    listen(listening, SOMAXCONN);

    sockaddr_in client;
    int clientSize = sizeof(client);

    SOCKET clientSocket = accept(listening, (sockaddr*)&client, &clientSize);

    char host[NI_MAXHOST];
    char service[NI_MAXSERV];

    ZeroMemory(host, NI_MAXHOST);
    ZeroMemory(service, NI_MAXSERV);

    if (getnameinfo((sockaddr*)&client, sizeof(client), host, NI_MAXHOST, service, NI_MAXSERV, 0) == 0)
    {
        cout << host << " connected on port " << service << endl;
    }
    else
    {
        inet_ntop(AF_INET, &client.sin_addr, host, NI_MAXHOST);
        cout << host << " connected on port " << ntohs(client.sin_port) << endl;
    }

    closesocket(listening);

    // СВОЁ условие выхода 2: если клиент молчит 30 секунд, сервер уходит по таймауту
    int timeout = 30000; // мс
    setsockopt(clientSocket, SOL_SOCKET, SO_RCVTIMEO, (char*)&timeout, sizeof(timeout));

    char buf[4096];

    while (true)
    {
        ZeroMemory(buf, 4096);

        int bytesReceived = recv(clientSocket, buf, 4096, 0);
        if (bytesReceived == SOCKET_ERROR)
        {
            // recv вернул ошибку по таймауту - клиент слишком долго молчал
            if (WSAGetLastError() == WSAETIMEDOUT)
            {
                cout << "Client is silent for 30 sec, server goes home (timeout)" << endl;
            }
            else
            {
                cerr << "Error in recv(). Quitting" << endl;
            }
            break;
        }

        if (bytesReceived == 0)
        {
            cout << "Client disconnected " << endl;
            break;
        }

        cout << string(buf, 0, bytesReceived) << endl;

        // СВОЁ условие выхода 1: спецслово quit от клиента
        if (string(buf, 0, bytesReceived - 1) == "quit")
        {
            string bye = "bye";
            send(clientSocket, bye.c_str(), bye.size() + 1, 0);
            cout << "Got 'quit', shutting down" << endl;
            break;
        }

        send(clientSocket, buf, bytesReceived + 1, 0);
    }

    closesocket(clientSocket);
    WSACleanup();
    return 0;
}
