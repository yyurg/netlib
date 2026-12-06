#pragma once 

#include <string.h> // strchr

#ifdef _WIN32
#include <windows.h> // close
#include <Winsock2.h> // sockaddr_storage
#include <Ws2def.h> // sockaddr_in
#include <Ws2ipdef.h> // sockaddr_in6
#include <ws2tcpip.h> // inet_ntop inet_pton
#else
#include <fcntl.h>
#include <unistd.h> // close
#include <arpa/inet.h> // inet_ntop inet_pton
#include <netinet/in.h> // sockaddr_in sockaddr_in6
#include <sys/socket.h> // sockaddr_storage
#endif

inline uint16_t ParseAddress(sockaddr_storage const * pAddr, char szIp[], size_t stIpChars)
{
    switch (pAddr->ss_family)
    {
        case AF_INET:
        {
            sockaddr_in const * pIn4Addr = reinterpret_cast<sockaddr_in const *>(pAddr);
            inet_ntop(pAddr->ss_family, &pIn4Addr->sin_addr, szIp, stIpChars);
            return ntohs(pIn4Addr->sin_port);
        }
        case AF_INET6:
        {
            sockaddr_in6 const * pIn6Addr = reinterpret_cast<sockaddr_in6 const *>(pAddr);
            inet_ntop(pAddr->ss_family, &pIn6Addr->sin6_addr, szIp, stIpChars);
            return ntohs(pIn6Addr->sin6_port);
        }
        default:
        {
            szIp[0] = '\0';
            return 0;
        }
    }
}

inline int GenerateAddress(sockaddr_storage * pAddr, char const * pcszIp, uint16_t ui16Port)
{
    memset(pAddr, 0, sizeof(sockaddr_storage));

    if (strchr(pcszIp, ':') != nullptr) // ip6
    {
        sockaddr_in6 * pIn6Addr = reinterpret_cast<sockaddr_in6 *>(pAddr);
#ifdef __FreeBSD__
        pIn6Addr->sin6_len = sizeof(sockaddr_in6);
#endif
        pIn6Addr->sin6_family = AF_INET6;
        pIn6Addr->sin6_port = htons(ui16Port);
        return inet_pton(AF_INET6, pcszIp, &pIn6Addr->sin6_addr) == 1 ? sizeof(sockaddr_in6) : -1;
    }
    else
    {
        sockaddr_in * pIn4Addr = reinterpret_cast<sockaddr_in *>(pAddr);
#ifdef __FreeBSD__
        pIn4Addr->sin_len = sizeof(sockaddr_in);
#endif
        pIn4Addr->sin_family = AF_INET;
        pIn4Addr->sin_port = htons(ui16Port);
        return inet_pton(AF_INET, pcszIp, &pIn4Addr->sin_addr) == 1 ? sizeof(sockaddr_in) : -1;
    }

    return -1;
}