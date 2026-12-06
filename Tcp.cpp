
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/uio.h>

#include "List.h"
#include "Memory.h"
#include "SockAddr.h"

#define TCP_CONNECT_READ_WRITE  0x30000000
#define TCP_CONNECT_READ        0x10000000
#define TCP_CONNECT_WRITE       0x20000000
#define TCP_CONNECT_READ_LOCK   0x40000000
#define TCP_CONNECT_WRITE_LOCK  0x80000000
#define TCP_CONNECT_SHUTDOWN    0x08000000

#define TCP_CONNECT_ATTENUATION_THRESHOLD 3
#define TCP_CONNECT_INIT_WINDOW_BYTES     8192
#define TCP_CONNECT_BATCH_IO_COUNT        64

#define TCP_CONNECT_CLOSE_CODE_ATTACH_READ_EVENT_ERROR    -1
#define TCP_CONNECT_CLOSE_CODE_ATTACH_WRITE_EVENT_ERROR   -2
#define TCP_CONNECT_CLOSE_CODE_READ_SOCKET_ERROR          -3
#define TCP_CONNECT_CLOSE_CODE_WRITE_SOCKET_ERROR         -4
#define TCP_CONNECT_CLOSE_CODE_SHUTDOWN                   -5
#define TCP_CONNECT_CLOSE_CODE_TERMINATED                 -6

inline bool SetNonBlocking(int i32Socket)
{
    int i32Flags = fcntl(i32Socket, F_GETFL, 0);
    if (i32Flags == -1)
    {
        return false;
    }

    if (fcntl(i32Socket, F_SETFL, i32Flags | O_NONBLOCK) == -1)
    {
        return false;
    }

    return true;
}

inline int CreateTcpSocket(int family)
{
#if defined(SOCK_NONBLOCK)
    int i32Socket = socket(family, SOCK_STREAM | SOCK_NONBLOCK, IPPROTO_TCP);
#else
    int i32Socket = socket(family, SOCK_STREAM, IPPROTO_TCP);
#endif
    if (i32Socket < 0)
    {
        return -1;
    }

    int i32Enable = 1;
    if (setsockopt(i32Socket, SOL_SOCKET, SO_REUSEADDR, &i32Enable, sizeof(int)) != 0)
    {
        ::close(i32Socket);
        return -1;
    }
#if defined(SO_NOSIGPIPE)
    int i32NoPipe = 1;
    if (setsockopt(i32Socket, SOL_SOCKET, SO_NOSIGPIPE, &i32NoPipe, sizeof(int)) != 0)
    {
        ::close(i32Socket);
        return -1;
    }
#endif
#if !defined(SOCK_NONBLOCK)
    if (!SetNonBlocking(i32Socket))
    {
        ::close(i32Socket);
        return -1;
    }
#endif

    return i32Socket;
}

void OnTcpMultiCloseConnectProxy(TcpMulti * pMulti, TcpConnect * pConn, int i32Code);
void OnTcpMultiDestroyConnectProxy(TcpMulti * pMulti, TcpConnect * pConn);
void OnTcpMultiCheckConnectProxy(TcpMulti * pMulti, TcpConnect * pConn, int i32Socket);

class TcpConnect : public DlistNode
{
public:
    TcpConnect(TcpMulti * pMulti, int i32Socket, TcpConnectAdapter const * pAdapter, char const * pcszIp, uint16_t ui16Port)
        : m_pMulti(pMulti)
        , m_i32Socket(i32Socket)
        , m_ui32Status(TCP_CONNECT_READ_WRITE + 1)
        , m_stDecreases(0)
        , m_stExpiredReadBytes(TCP_CONNECT_INIT_WINDOW_BYTES)
        , m_stTotalReadBytes(0)
        , m_stTotalWriteBytes(0)
        , m_stWriteOffset(0)
        , m_oAdapter(*pAdapter)
    {
        strncpy(m_szIp, pcszIp, sizeof(m_szIp) - 1);
        m_szIp[sizeof(m_szIp) - 1] = '\0';
        m_ui16Port = ui16Port;
    }

    ~TcpConnect()
    {
        ::close(m_i32Socket);
    }

    static TcpConnect * FromReadEventSlot(void ** ppvEvent)
    {
        return reinterpret_cast<TcpConnect *>(reinterpret_cast<uint8_t *>(ppvEvent) - offsetof(TcpConnect, m_pvReadEvent));
    }

    static TcpConnect * FromWriteEventSlot(void ** ppvEvent)
    {
        return reinterpret_cast<TcpConnect *>(reinterpret_cast<uint8_t *>(ppvEvent) - offsetof(TcpConnect, m_pvWriteEvent));
    }

    void retain()
    {
        ++m_ui32Status;
    }

    void discard()
    {
        if (--m_ui32Status == 0)
        {
            OnTcpMultiDestroyConnectProxy(m_pMulti, this);
        }
    }

    void start()
    {
        m_oAdapter.m_pfnOnTcpConnectSubmitReadBuffer(m_oAdapter.m_pvCtx, this, m_stExpiredReadBytes);
    }

    void stop(int i32Code)
    {
        if ((m_ui32Status & TCP_CONNECT_READ_WRITE) != 0)
        {
            close(i32Code);
        }
    }

    void close(int i32Code)
    {
        m_ui32Status &= ~(TCP_CONNECT_READ_WRITE | TCP_CONNECT_SHUTDOWN);
        OnTcpMultiCloseConnectProxy(m_pMulti, this, i32Code);
    }

    void clear()
    {
        if (m_stTotalReadBytes > 0)
        {
            m_oAdapter.m_pfnOnTcpConnectDetachReadEvent(m_oAdapter.m_pvCtx, this, m_i32Socket, &m_pvReadEvent);
        }

        if (m_stTotalWriteBytes > 0)
        {
            m_oAdapter.m_pfnOnTcpConnectDetachWriteEvent(m_oAdapter.m_pvCtx, this, m_i32Socket, &m_pvWriteEvent);
        }

        flushReadStream();
        flushWriteStream();
        discard();
    }

    void shutdown()
    {
        if ((m_ui32Status & (TCP_CONNECT_WRITE | TCP_CONNECT_SHUTDOWN)) != TCP_CONNECT_WRITE)
        {
            return;
        }

        if (m_stTotalWriteBytes > 0 || (m_ui32Status & TCP_CONNECT_WRITE_LOCK) != 0)
        {
            m_ui32Status |= TCP_CONNECT_SHUTDOWN;
            return;
        }

        shutdown(TCP_CONNECT_WRITE, TCP_CONNECT_READ, SHUT_WR);
    }

    void submitReadBuffer(BufferBlock * pHead, BufferBlock * pTail, size_t stBytes)
    {
        m_queReadings.pushTail(pHead, pTail);
        m_stTotalReadBytes += stBytes;
        if (m_stTotalReadBytes > stBytes || (m_ui32Status & TCP_CONNECT_READ_LOCK) != 0)
        {
            return;
        }

        if (m_stTotalReadBytes == 0 || (m_ui32Status & TCP_CONNECT_READ) == 0)
        {
            flushReadStream();
            return;
        }

        if (m_oAdapter.m_pfnOnTcpConnectAttachReadEvent(m_oAdapter.m_pvCtx, this, m_i32Socket, &m_pvReadEvent))
        {
            return;
        }

        flushReadStream();
        stop(TCP_CONNECT_CLOSE_CODE_ATTACH_READ_EVENT_ERROR);
    }

    void submitWriteStream(BufferBlock * pHead, BufferBlock * pTail, size_t stBytes)
    {
        m_queWritings.pushTail(pHead, pTail);
        m_stTotalWriteBytes += stBytes;
        if (m_stTotalWriteBytes > stBytes || (m_ui32Status & TCP_CONNECT_WRITE_LOCK) != 0)
        {
            return;
        }

        if (m_stTotalWriteBytes == 0 || (m_ui32Status & TCP_CONNECT_WRITE) == 0)
        {
            flushWriteStream();
            return;
        }

        if (m_oAdapter.m_pfnOnTcpConnectAttachWriteEvent(m_oAdapter.m_pvCtx, this, m_i32Socket, &m_pvWriteEvent))
        {
            return;
        }

        flushWriteStream();
        stop(TCP_CONNECT_CLOSE_CODE_ATTACH_WRITE_EVENT_ERROR);
    }

    BufferBlock * getReadStream()
    {
        return m_queReadings.head();
    }

    BufferBlock * getWriteStream()
    {
        return m_queWritings.head();
    }

    ssize_t onRead()
    {
        iovec aIos[TCP_CONNECT_BATCH_IO_COUNT];
        int len = loadIos(m_queReadings, aIos, TCP_CONNECT_BATCH_IO_COUNT);
        return readv(m_i32Socket, aIos, len);
    }

    ssize_t onWrite()
    {
        iovec aIos[TCP_CONNECT_BATCH_IO_COUNT];
        int len = loadIos(m_queWritings, aIos, TCP_CONNECT_BATCH_IO_COUNT);
        return writev(m_i32Socket, aIos, len);
    }

    bool onReadComplete(ssize_t sstBytes)
    {
        m_ui32Status |= TCP_CONNECT_READ_LOCK;
        bool r = handleReadEvent(sstBytes);
        m_ui32Status &= ~TCP_CONNECT_READ_LOCK;
        return r;
    }

    bool onWriteComplete(ssize_t sstBytes)
    {
        m_ui32Status |= TCP_CONNECT_WRITE_LOCK;
        bool r = handleWriteEvent(sstBytes);
        m_ui32Status &= ~TCP_CONNECT_WRITE_LOCK;
        return r;
    }

    bool checkWrite(TcpClientAdapter const & adapter)
    {
        return adapter.m_pfnOnTcpConnectAttachWriteEvent(adapter.m_pvCtx, this, m_i32Socket, &m_pvWriteEvent);
    }

    void abortWrite(TcpClientAdapter const & adapter)
    {
        adapter.m_pfnOnTcpConnectDetachWriteEvent(adapter.m_pvCtx, this, m_i32Socket, &m_pvWriteEvent);
    }

    void canWrite()
    {
        OnTcpMultiCheckConnectProxy(m_pMulti, this, m_i32Socket);
    }

private:
    int loadIos(SlistQueue<BufferBlock> & queue, iovec aIos[], int n)
    {
        int len = 0;
        BufferBlock * pScan = queue.head();
        do 
        {
            if (pScan->m_stBytes > 0)
            {
                iovec * p = &aIos[len++];
                p->iov_base = pScan->m_pui8Buf;
                p->iov_len = pScan->m_stBytes;
            }
            pScan = queue.forward(pScan);
        }
        while (pScan != nullptr && len < n);

        return len;
    }

    void stuffReadStream()
    {
        if (m_stExpiredReadBytes > m_stTotalReadBytes)
        {
            m_oAdapter.m_pfnOnTcpConnectSubmitReadBuffer(m_oAdapter.m_pvCtx, this, m_stExpiredReadBytes - m_stTotalReadBytes);
        }
    }

    void flushReadStream()
    {
        while (!m_queReadings.empty())
        {
            BufferBlock * pBuf = m_queReadings.popHead();
            m_stTotalReadBytes -= pBuf->m_stBytes;
            m_oAdapter.m_pfnOnTcpConnectCaptureReadStream(m_oAdapter.m_pvCtx, this, pBuf, 0);
        }
    }

    void flushWriteStream()
    {
        if (m_stWriteOffset > 0)
        {
            BufferBlock * pBuf = m_queWritings.head();
            pBuf->m_stBytes += m_stWriteOffset;
            pBuf->m_pui8Buf -= m_stWriteOffset;
            m_stWriteOffset = 0;
        }

        while (!m_queWritings.empty())
        {
            BufferBlock * pBuf = m_queWritings.popHead();
            m_stTotalWriteBytes -= pBuf->m_stBytes;
            m_oAdapter.m_pfnOnTcpConnectDeliverWriteStream(m_oAdapter.m_pvCtx, this, pBuf);
        }
    }

    void updateReadWindow(size_t stBytes)
    {
        if (stBytes >= m_stExpiredReadBytes)
        {
            m_stExpiredReadBytes <<= 1;
            if (stBytes >= m_stExpiredReadBytes)
            {
                m_stExpiredReadBytes = stBytes << 1;
            }
        }
        else 
        {
            size_t stExpiredBytes = ((m_stExpiredReadBytes << 1) / 3) + 1;
            if (stBytes < stExpiredBytes)
            {
                if (m_stDecreases < TCP_CONNECT_ATTENUATION_THRESHOLD)
                {
                    ++m_stDecreases;
                    return;
                }

                m_stExpiredReadBytes = stExpiredBytes;
            }
        }

        m_stDecreases = 0;
    }

    void shutdown(uint32_t ui32Flag1, uint32_t ui32Flag2, int i32Flag3)
    {
        m_ui32Status &= ~ui32Flag1;
        if ((m_ui32Status & ui32Flag2) == 0)
        {
            OnTcpMultiCloseConnectProxy(m_pMulti, this, TCP_CONNECT_CLOSE_CODE_SHUTDOWN);
        }
        else 
        {
            ::shutdown(m_i32Socket, i32Flag3);
        }
    }

    void handleReadStream(size_t stBytes)
    {
        for (;;)
        {
            BufferBlock * pBuf = m_queReadings.popHead();
            m_stTotalReadBytes -= pBuf->m_stBytes;
            if (pBuf->m_stBytes >= stBytes)
            {
                m_oAdapter.m_pfnOnTcpConnectCaptureReadStream(m_oAdapter.m_pvCtx, this, pBuf, stBytes);
                break;
            }

            stBytes -= pBuf->m_stBytes;
            m_oAdapter.m_pfnOnTcpConnectCaptureReadStream(m_oAdapter.m_pvCtx, this, pBuf, pBuf->m_stBytes);
        }
    }

    void handleWriteStream(size_t stBytes)
    {
        BufferBlock * pBuf = m_queWritings.head();
        if (stBytes < pBuf->m_stBytes)
        {
label_record_write_bytes:
            pBuf->m_stBytes -= stBytes;
            pBuf->m_pui8Buf += stBytes;
            m_stWriteOffset += stBytes;
            return;
        }

        stBytes -= pBuf->m_stBytes;
        if (m_stWriteOffset > 0)
        {
            pBuf->m_stBytes += m_stWriteOffset;
            pBuf->m_pui8Buf -= m_stWriteOffset;
            m_stWriteOffset = 0;
        }

        for (;;)
        {
            m_queWritings.popHead();
            m_stTotalWriteBytes -= pBuf->m_stBytes;
            m_oAdapter.m_pfnOnTcpConnectDeliverWriteStream(m_oAdapter.m_pvCtx, this, pBuf);
            if (stBytes == 0)
            {
                break;
            }

            pBuf = m_queWritings.head();
            if (stBytes < pBuf->m_stBytes)
            {
                goto label_record_write_bytes;
            }

            stBytes -= pBuf->m_stBytes;
        }
    }

    bool handleReadEvent(ssize_t sstBytes)
    {
        if (sstBytes > 0)
        {
            handleReadStream(static_cast<size_t>(sstBytes));
            if ((m_ui32Status & TCP_CONNECT_READ) == 0)
            {
                goto label_flush_stream;
            }

            updateReadWindow(static_cast<size_t>(sstBytes));
            stuffReadStream();
            if (m_stTotalReadBytes == 0)
            {
                goto label_flush_stream;
            }

            return true;
        }

        if (sstBytes == 0)
        {
            if ((m_ui32Status & TCP_CONNECT_READ) != 0)
            {
                shutdown(TCP_CONNECT_READ, TCP_CONNECT_WRITE, SHUT_RD);
            }
            goto label_flush_stream;
        }

        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
        {
            return true;
        }

        stop(TCP_CONNECT_CLOSE_CODE_READ_SOCKET_ERROR);
label_flush_stream:
        flushReadStream();
        return false;
    }

    bool handleWriteEvent(ssize_t sstBytes)
    {
        if (sstBytes > 0)
        {
            handleWriteStream(static_cast<size_t>(sstBytes));
            if ((m_ui32Status & TCP_CONNECT_WRITE) == 0)
            {
                goto label_flush_stream;
            }

            if (m_stTotalWriteBytes == 0)
            {
                if ((m_ui32Status & TCP_CONNECT_SHUTDOWN) != 0)
                {
                    shutdown(TCP_CONNECT_WRITE | TCP_CONNECT_SHUTDOWN, TCP_CONNECT_READ, SHUT_WR);
                }
                goto label_flush_stream;
            }

            return true;
        }

        if (sstBytes == 0 || errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
        {
            return true;
        }

        stop(TCP_CONNECT_CLOSE_CODE_WRITE_SOCKET_ERROR);
label_flush_stream:
        flushWriteStream();
        return false;
    }

private:
    TcpMulti * m_pMulti;

    int m_i32Socket;
    uint32_t m_ui32Status;

    size_t m_stDecreases;
    size_t m_stExpiredReadBytes;
    size_t m_stTotalReadBytes;
    size_t m_stTotalWriteBytes;
    size_t m_stWriteOffset;

    SlistQueue<BufferBlock> m_queReadings;
    SlistQueue<BufferBlock> m_queWritings;

    void * m_pvReadEvent;
    void * m_pvWriteEvent;
    TcpConnectAdapter m_oAdapter;

    char m_szIp[48];
    uint16_t m_ui16Port;
};

class TcpMulti
{
public:
    TcpMulti()
        : m_ui32ConnCount(0)
        , m_pfnOnTcpConnectConstruct(&netlib_tcp_connect_construct)
        , m_pfnOnTcpConnectDestroy(&netlib_tcp_connect_destroy)
        , m_pfnOnTcpConnectClose(nullptr)
    {

    }

    void setConnectAllocator(void * pvCtx, AcquireFuncPtr pfnAcquire, RecycleFuncPtr pfnRecycle)
    {
        m_oPool.m_pvCtx = pvCtx;
        m_oPool.m_pfnAcquire = pfnAcquire;
        m_oPool.m_pfnRecycle = pfnRecycle;
    }

    void setConnectConstructor(OnTcpConnectConstructFuncPtr pfnOnTcpConnectConstruct, OnTcpConnectDestroyFuncPtr pfnOnTcpConnectDestroy)
    {
        m_pfnOnTcpConnectConstruct = pfnOnTcpConnectConstruct;
        m_pfnOnTcpConnectDestroy = pfnOnTcpConnectDestroy;
    }

    void setConnectCloseHook(OnTcpConnectCloseFuncPtr pfnOnTcpConnectClose)
    {
        m_pfnOnTcpConnectClose = pfnOnTcpConnectClose;
    }

    void flush()
    {
        DlistNode const * pDirty = m_queActiveConns.dirty();
        DlistNode * pScan = m_queActiveConns.head();
        while (pScan != pDirty)
        {
            TcpConnect * pConn = static_cast<TcpConnect *>(pScan);
            pScan = m_queActiveConns.forward(pScan);
            pConn->close(TCP_CONNECT_CLOSE_CODE_TERMINATED);
        }
    }

    void process()
    {
        while (!m_queDirtyConns.empty())
        {
            static_cast<TcpConnect *>(m_queDirtyConns.popHead())->clear();
        }
    }

    void closeConn(TcpConnect * pConn, int i32Code)
    {
        m_queActiveConns.dechain(pConn);
        m_queDirtyConns.pushTail(pConn);
        if (m_pfnOnTcpConnectClose != nullptr)
        {
            m_pfnOnTcpConnectClose(pConn, i32Code);
        }
    }

    void destroyConn(TcpConnect * pConn)
    {
        m_oPool.recycle(m_pfnOnTcpConnectDestroy(pConn));
        --m_ui32ConnCount;
    }

protected:
    void startConn(TcpConnect * pConn)
    {
        m_queActiveConns.pushTail(pConn);
        ++m_ui32ConnCount;
        pConn->start();
    }

protected:
    unsigned int m_ui32ConnCount;
    DlistCircle<DlistNode> m_queActiveConns;
    DlistCircle<DlistNode> m_queDirtyConns;

    Pool m_oPool;

    OnTcpConnectConstructFuncPtr m_pfnOnTcpConnectConstruct;
    OnTcpConnectDestroyFuncPtr m_pfnOnTcpConnectDestroy;

    OnTcpConnectCloseFuncPtr m_pfnOnTcpConnectClose;
};

class TcpServer : public TcpMulti
{
public:
    TcpServer(TcpServerAdapter const * pAdapter) : m_oAdapter(*pAdapter)
    {

    }

    static TcpServer * FromListenEventSlot(void ** ppvEvent)
    {
        return reinterpret_cast<TcpServer *>(reinterpret_cast<uint8_t *>(ppvEvent) - offsetof(TcpServer, m_pvEvent));
    }

    bool listen(char const * pcszIp, uint16_t ui16Port, int i32Backlogs)
    {
        sockaddr_storage addr;
        int len = GenerateAddress(&addr, pcszIp, ui16Port);
        if (len < 0)
        {
            return false;
        }

        m_i32Socket = CreateTcpSocket(addr.ss_family);
        if (m_i32Socket < 0)
        {
            return false;
        }

        if (::bind(m_i32Socket, reinterpret_cast<sockaddr *>(&addr), static_cast<socklen_t>(len)) != 0 || ::listen(m_i32Socket, i32Backlogs) != 0)
        {
            ::close(m_i32Socket);
            return false;
        }

        if (!m_oAdapter.m_pfnOnTcpServerAttachListenEvent(m_oAdapter.m_pvCtx, this, m_i32Socket, &m_pvEvent))
        {
            ::close(m_i32Socket);
            return false;
        }

        return true;
    }

    int accept(TcpConnectAdapter const * pAdapter)
    {
        sockaddr_storage addr;
        socklen_t len = static_cast<socklen_t>(sizeof(sockaddr_storage));
#if (defined(__linux__) || defined(__FreeBSD__)) && defined(SOCK_NONBLOCK)
        int i32Socket = ::accept4(m_i32Socket, reinterpret_cast<struct sockaddr *>(&addr), &len, SOCK_NONBLOCK);
#else
        int i32Socket = ::accept(m_i32Socket, reinterpret_cast<struct sockaddr *>(&addr), &len);
#endif
        if (i32Socket < 0)
        {
            return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? 0 : -1;
        }

        char szIp[48];
        uint16_t ui16Port = ParseAddress(&addr, szIp, sizeof(szIp));
        if (ui16Port == 0)
        {
            ::close(i32Socket);
            return -1;
        }
#if !((defined(__linux__) || defined(__FreeBSD__)) && defined(SOCK_NONBLOCK))
        if (!SetNonBlocking(i32Socket))
        {
            ::close(i32Socket);
            return -1;
        }
#endif
        void * pvMem = m_oPool.acquire(sizeof(TcpConnect));
        if (pvMem == nullptr)
        {
            ::close(i32Socket);
        }
        else 
        {
            startConn(m_pfnOnTcpConnectConstruct(pvMem, this, i32Socket, pAdapter, szIp, ui16Port));
        }

        return 1;
    }

    void stop()
    {
        m_oAdapter.m_pfnOnTcpServerDetachListenEvent(m_oAdapter.m_pvCtx, this, m_i32Socket, &m_pvEvent);
        ::close(m_i32Socket);
        flush();
    }

private:
    int m_i32Socket;
    void * m_pvEvent;

    TcpServerAdapter m_oAdapter;
};

class TcpClient : public TcpMulti
{
public:
    TcpClient(TcpClientAdapter const * pAdapter) : m_oAdapter(*pAdapter)
    {

    }

    void flush()
    {
        while (!m_quePendingConns.empty())
        {
            TcpConnect * pConn = static_cast<TcpConnect *>(m_quePendingConns.popHead());
            pConn->abortWrite(m_oAdapter);
            m_oPool.recycle(m_pfnOnTcpConnectDestroy(pConn));
        }

        TcpMulti::flush();
    }

    TcpConnect * connect(TcpConnectAdapter const * pAdapter, char const * pcszIp, uint16_t ui16Port)
    {
        sockaddr_storage addr;
        int len = GenerateAddress(&addr, pcszIp, ui16Port);
        if (len < 0)
        {
            return nullptr;
        }

        int i32Socket = CreateTcpSocket(addr.ss_family);
        if (i32Socket < 0)
        {
            return nullptr;
        }

        if (::connect(i32Socket, reinterpret_cast<sockaddr *>(&addr), static_cast<socklen_t>(len)) != 0 && errno != EINPROGRESS)
        {
            ::close(i32Socket);
            return nullptr;
        }

        void * pvMem = m_oPool.acquire(sizeof(TcpConnect));
        if (pvMem == nullptr)
        {
            ::close(i32Socket);
            return nullptr;
        }

        TcpConnect * pConn = m_pfnOnTcpConnectConstruct(pvMem, this, i32Socket, pAdapter, pcszIp, ui16Port);
        if (!pConn->checkWrite(m_oAdapter))
        {
            m_oPool.recycle(m_pfnOnTcpConnectDestroy(pConn));
            return nullptr;
        }

        m_quePendingConns.pushTail(pConn);
        return pConn;
    }

    void checkConnect(TcpConnect * pConn, int i32Socket)
    {
        m_quePendingConns.dechain(pConn);

        int error;
        socklen_t len = sizeof(error);
        getsockopt(i32Socket, SOL_SOCKET, SO_ERROR, &error, &len);
        if (error != 0)
        {
            m_oAdapter.m_pfnOnTcpClientEstablishConnectError(m_oAdapter.m_pvCtx, this, pConn, error);
            m_oPool.recycle(m_pfnOnTcpConnectDestroy(pConn));
        }
        else 
        {
            startConn(pConn);
            m_oAdapter.m_pfnOnTcpClientEstablishedConnect(m_oAdapter.m_pvCtx, this, pConn);
        }
    }

private:
    DlistCircle<DlistNode> m_quePendingConns;

    TcpClientAdapter m_oAdapter;
};

void OnTcpMultiCloseConnectProxy(TcpMulti * pMulti, TcpConnect * pConn, int i32Code)
{
    pMulti->closeConn(pConn, i32Code);
}

void OnTcpMultiDestroyConnectProxy(TcpMulti * pMulti, TcpConnect * pConn)
{
    pMulti->destroyConn(pConn);
}

void OnTcpMultiCheckConnectProxy(TcpMulti * pMulti, TcpConnect * pConn, int i32Socket)
{
    static_cast<TcpClient *>(pMulti)->checkConnect(pConn, i32Socket);
}


//////////////////////////////////////////////////
//
// NetLib Interface
//
//////////////////////////////////////////////////

extern "C" size_t netlib_tcp_connect_get_size()
{
    return sizeof(TcpConnect);
}

extern "C" TcpConnect * netlib_tcp_connect_construct(void * pvMem, TcpMulti * pMulti, int i32Socket, TcpConnectAdapter const * pAdapter, char const * pcszIp, uint16_t ui16Port)
{
    return construct<TcpConnect>(pvMem, pMulti, i32Socket, pAdapter, pcszIp, ui16Port);
}

extern "C" void * netlib_tcp_connect_destroy(TcpConnect * pConn)
{
    return destroy(pConn);
}

extern "C" void netlib_tcp_connect_retain(TcpConnect * pConn)
{
    pConn->retain();
}

extern "C" void netlib_tcp_connect_discard(TcpConnect * pConn)
{
    pConn->discard();
}

extern "C" void netlib_tcp_connect_stop(TcpConnect * pConn, int i32Code)
{
    pConn->stop(i32Code);
}

extern "C" void netlib_tcp_connect_shutdown(TcpConnect * pConn)
{
    pConn->shutdown();
}

extern "C" void netlib_tcp_connect_submit_read_buffer(TcpConnect * pConn, BufferBlock * pHead, BufferBlock * pTail, size_t stBytes)
{
    pConn->submitReadBuffer(pHead, pTail, stBytes);
}

extern "C" void netlib_tcp_connect_submit_write_stream(TcpConnect * pConn, BufferBlock * pHead, BufferBlock * pTail, size_t stBytes)
{
    pConn->submitWriteStream(pHead, pTail, stBytes);
}

extern "C" BufferBlock * netlib_tcp_connect_get_read_stream(TcpConnect * pConn)
{
    return pConn->getReadStream();
}

extern "C" BufferBlock * netlib_tcp_connect_get_write_stream(TcpConnect * pConn)
{
    return pConn->getWriteStream();
}

extern "C" ssize_t netlib_tcp_connect_on_read(TcpConnect * pConn)
{
    return pConn->onRead();
}

extern "C" ssize_t netlib_tcp_connect_on_write(TcpConnect * pConn)
{
    return pConn->onWrite();
}

extern "C" bool netlib_tcp_connect_on_read_complete(TcpConnect * pConn, ssize_t sstBytes)
{
    return pConn->onReadComplete(sstBytes);
}

extern "C" bool netlib_tcp_connect_on_write_complete(TcpConnect * pConn, ssize_t sstBytes)
{
    return pConn->onWriteComplete(sstBytes);
}

extern "C" TcpConnect * netlib_tcp_connect_from_read_event_slot(void ** ppvEvent)
{
    return TcpConnect::FromReadEventSlot(ppvEvent);
}

extern "C" TcpConnect * netlib_tcp_connect_from_write_event_slot(void ** ppvEvent)
{
    return TcpConnect::FromWriteEventSlot(ppvEvent);
}

extern "C" void netlib_tcp_connect_can_write(TcpConnect * pConn)
{
    pConn->canWrite();
}

extern "C" size_t netlib_tcp_server_get_size()
{
    return sizeof(TcpServer);
}

extern "C" TcpServer * netlib_tcp_server_construct(void * pvMem, TcpServerAdapter const * pAdapter)
{
    return construct<TcpServer>(pvMem, pAdapter);
}

extern "C" void * netlib_tcp_server_destroy(TcpServer * pServer)
{
    return destroy(pServer);
}

extern "C" void netlib_tcp_server_set_connect_allocator(TcpServer * pServer, void * pvCtx, AcquireFuncPtr pfnAcquire, RecycleFuncPtr pfnRecycle)
{
    pServer->setConnectAllocator(pvCtx, pfnAcquire, pfnRecycle);
}

extern "C" void netlib_tcp_server_set_connect_constructor(TcpServer * pServer, OnTcpConnectConstructFuncPtr pfnOnTcpConnectConstruct, OnTcpConnectDestroyFuncPtr pfnOnTcpConnectDestroy)
{
    pServer->setConnectConstructor(pfnOnTcpConnectConstruct, pfnOnTcpConnectDestroy);
}

extern "C" void netlib_tcp_server_set_connect_close_hook(TcpServer * pServer, OnTcpConnectCloseFuncPtr pfnOnTcpConnectCloseFunc)
{
    pServer->setConnectCloseHook(pfnOnTcpConnectCloseFunc);
}

extern "C" void netlib_tcp_server_flush(TcpServer * pServer)
{
    pServer->flush();
}

extern "C" void netlib_tcp_server_process(TcpServer * pServer)
{
    pServer->process();
}

extern "C" bool netlib_tcp_server_listen(TcpServer * pServer, char const * pcszIp, uint16_t ui16Port, int i32Backlogs)
{
    return pServer->listen(pcszIp, ui16Port, i32Backlogs);
}

extern "C" int netlib_tcp_server_accept(TcpServer * pServer, TcpConnectAdapter const * pAdapter)
{
    return pServer->accept(pAdapter);
}

extern "C" void netlib_tcp_server_stop(TcpServer * pServer)
{
    pServer->stop();
}

extern "C" TcpServer * netlib_tcp_server_from_listen_event_slot(void ** ppvEvent)
{
    return TcpServer::FromListenEventSlot(ppvEvent);
}

extern "C" size_t netlib_tcp_client_get_size()
{
    return sizeof(TcpClient);
}

extern "C" TcpClient * netlib_tcp_client_construct(void * pvMem, TcpClientAdapter const * pAdapter)
{
    return construct<TcpClient>(pvMem, pAdapter);
}

extern "C" void * netlib_tcp_client_destroy(TcpClient * pClient)
{
    return destroy(pClient);
}

extern "C" void netlib_tcp_client_set_connect_allocator(TcpClient * pClient, void * pvCtx, AcquireFuncPtr pfnAcquire, RecycleFuncPtr pfnRecycle)
{
    pClient->setConnectAllocator(pvCtx, pfnAcquire, pfnRecycle);
}

extern "C" void netlib_tcp_client_set_connect_constructor(TcpClient * pClient, OnTcpConnectConstructFuncPtr pfnOnTcpConnectConstruct, OnTcpConnectDestroyFuncPtr pfnOnTcpConnectDestroy)
{
    pClient->setConnectConstructor(pfnOnTcpConnectConstruct, pfnOnTcpConnectDestroy);
}

extern "C" void netlib_tcp_client_set_connect_close_hook(TcpClient * pClient, OnTcpConnectCloseFuncPtr pfnOnTcpConnectCloseFunc)
{
    pClient->setConnectCloseHook(pfnOnTcpConnectCloseFunc);
}

extern "C" void netlib_tcp_client_flush(TcpClient * pClient)
{
    pClient->flush();
}

extern "C" void netlib_tcp_client_process(TcpClient * pClient)
{
    pClient->process();
}

extern "C" TcpConnect * netlib_tcp_client_connect(TcpClient * pClient, TcpConnectAdapter const * pAdapter, char const * pcszIp, uint16_t ui16Port)
{
    return pClient->connect(pAdapter, pcszIp, ui16Port);
}