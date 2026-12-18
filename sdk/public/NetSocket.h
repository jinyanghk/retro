// sdk/public/NetSocket.h
#pragma once
#include "NetworkSnapshotPOD.h"
#include <cstdint>
#include <cstring>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    using SocketHandle = SOCKET;
    static constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <fcntl.h>
    #include <unistd.h>
    using SocketHandle = int;
    static constexpr SocketHandle kInvalidSocket = -1;
#endif

static constexpr uint32_t kNetMagic = 0x52455452; // 'RETR'
static constexpr uint32_t kMaxNetEntities = 256;  // Fits comfortably inside a single UDP datagram (~42 KB)

enum NetPacketType : uint8_t {
    PKT_CLIENT_CMD      = 1,
    PKT_SERVER_SNAPSHOT = 2,
};

#pragma pack(push, 1)
struct NetCmdPacket {
    uint32_t       magic = kNetMagic;
    uint8_t        type  = PKT_CLIENT_CMD;
    PlayerInputCmd cmd{};
};

struct NetSnapshotPacket {
    uint32_t       magic       = kNetMagic;
    uint8_t        type        = PKT_SERVER_SNAPSHOT;
    uint32_t       serverTick  = 0;
    PlayerStatePOD player{};
    uint32_t       entityCount = 0;
    EntityStatePOD entities[kMaxNetEntities]{};
};
#pragma pack(pop)

struct NetAddress {
    sockaddr_in addr{};
    bool valid = false;
};

class UdpSocket {
public:
    static bool InitSubsystem() {
#ifdef _WIN32
        WSADATA wsa{};
        return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
#else
        return true;
#endif
    }

    static void ShutdownSubsystem() {
#ifdef _WIN32
        WSACleanup();
#endif
    }

    bool Open(uint16_t bindPort = 0) {
        m_sock = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (m_sock == kInvalidSocket) return false;

        // Increase OS socket buffers so ~42KB snapshot packets never drop locally
        int bufSize = 512 * 1024;
        setsockopt(m_sock, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&bufSize), sizeof(bufSize));
        setsockopt(m_sock, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&bufSize), sizeof(bufSize));

        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_addr.s_addr = INADDR_ANY;
        local.sin_port = htons(bindPort);

        if (::bind(m_sock, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) {
            Close();
            return false;
        }

#ifdef _WIN32
        u_long nonBlocking = 1;
        ioctlsocket(m_sock, FIONBIO, &nonBlocking);
#else
        int flags = fcntl(m_sock, F_GETFL, 0);
        fcntl(m_sock, F_SETFL, flags | O_NONBLOCK);
#endif
        return true;
    }

    void Close() {
        if (m_sock != kInvalidSocket) {
#ifdef _WIN32
            closesocket(m_sock);
#else
            ::close(m_sock);
#endif
            m_sock = kInvalidSocket;
        }
    }

    static NetAddress MakeAddress(const char* ip, uint16_t port) {
        NetAddress out{};
        out.addr.sin_family = AF_INET;
        out.addr.sin_port = htons(port);
        if (inet_pton(AF_INET, ip, &out.addr.sin_addr) == 1) {
            out.valid = true;
        }
        return out;
    }

    bool SendTo(const void* data, size_t size, const NetAddress& dst) {
        if (m_sock == kInvalidSocket || !dst.valid) return false;
        int sent = ::sendto(m_sock, reinterpret_cast<const char*>(data), static_cast<int>(size), 0,
                            reinterpret_cast<const sockaddr*>(&dst.addr), sizeof(dst.addr));
        return sent == static_cast<int>(size);
    }

    int RecvFrom(void* buf, size_t maxSize, NetAddress* outSender = nullptr) {
        if (m_sock == kInvalidSocket) return -1;
        sockaddr_in sender{};
        socklen_t senderLen = sizeof(sender);
        int n = ::recvfrom(m_sock, reinterpret_cast<char*>(buf), static_cast<int>(maxSize), 0,
                           reinterpret_cast<sockaddr*>(&sender), &senderLen);
        if (n > 0 && outSender) {
            outSender->addr = sender;
            outSender->valid = true;
        }
        return n;
    }

private:
    SocketHandle m_sock = kInvalidSocket;
};
