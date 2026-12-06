#pragma once

#include <stdint.h>
#include <sys/types.h>


//////////////////////////////////////////////////
//
// Result Code define
//
//////////////////////////////////////////////////

#define NETLIB_RESULT_SUCCESS         0    // success
#define NETLIB_RESULT_DISCARD         1    // nerver startup
#define NETLIB_RESULT_CANCEL          2    // cancel when processing
#define NETLIB_RESULT_TIMEOUT         3    // expire when processing
#define NETLIB_RESULT_EXCEPT          4    // error occurred when processing
#define NETLIB_RESULT_ERROR           5    // error result


//////////////////////////////////////////////////
//
// Pluggable Memory Allocator
//
//////////////////////////////////////////////////

typedef void * (*AllocateFuncPtr)(size_t stBytes);
typedef void (*DeallocateFuncPtr)(void * pvMem);
typedef void * (*AcquireFuncPtr)(void * pvCtx, size_t stBytes);
typedef void (*RecycleFuncPtr)(void * pvCtx, void * pvMem);

// default is malloc/free
extern "C" void netlib_set_default_allocator(AllocateFuncPtr pfnAllocate, DeallocateFuncPtr pfnDeallocate);


//////////////////////////////////////////////////
//
// Log
//
//////////////////////////////////////////////////

typedef void (*PrintLogFuncPtr)(void * pvCtx, char const * pcszFormat, ...);

//---------------------------------------------------------------------------------------------------------------------------------------------
// LogLevel\LogType |    KQUEUE    |     EPOLL    |    TIMER     |      DNS      |     UDP      |     TCP      |     HTTP     |     CURL      |
//---------------------------------------------------------------------------------------------------------------------------------------------
//      DEBUG       |              |              |              |               |              |              |              |               |
//---------------------------------------------------------------------------------------------------------------------------------------------
//      INFO        |              |              |              |               |              |              |              |               |
//---------------------------------------------------------------------------------------------------------------------------------------------
//      WARN        |              |              |              |               |              |              |              |               |
//---------------------------------------------------------------------------------------------------------------------------------------------
//      ERROR       |              |              |              |               |              |              |              |               |
//---------------------------------------------------------------------------------------------------------------------------------------------
//      FATAL       |              |              |              |               |              |              |              |               |
//---------------------------------------------------------------------------------------------------------------------------------------------

extern "C" void netlib_enable_log(char const * pcszType, ...);
extern "C" void netlib_disable_log(char const * pcszType, ...);

// When netlib generate a log line, call this callback to notify application
extern "C" void netlib_set_print_log_callback(void * pvCtx, PrintLogFuncPtr pfnPrintLog);


//////////////////////////////////////////////////
//
// Task
//
//////////////////////////////////////////////////

typedef void (*HandleTaskFuncPtr)(void * pvTask);
typedef void (*QueueTaskFuncPtr)(void * pvCtx, void * pvTask, HandleTaskFuncPtr pfnHandleTask);

extern "C" void netlib_set_queue_task_callback(void * pvCtx, QueueTaskFuncPtr pfnQueueTask);


//////////////////////////////////////////////////
//
// Buffer
//
//////////////////////////////////////////////////

struct BufferBlock
{
    BufferBlock * m_pNext;
    size_t m_stReserved;
    size_t m_stBytes;
    uint8_t * m_pui8Buf;
};


//////////////////////////////////////////////////
//
// Timer
//
//////////////////////////////////////////////////

struct Scheduler;
class Timer;

typedef void (*OnSchedulerCallbackFuncPtr)(Timer * pTimer, Scheduler * pScheduler, int i32ResultCode);

struct Scheduler
{   
    union 
    {
        Scheduler ** m_ppPrev;
        Scheduler * m_pSibling;
    };
    union 
    {
        Scheduler * m_pChild;
        Scheduler * m_pNext;
    };
    Scheduler * m_pParent;

    size_t m_stTickCount;
    void * m_pvCtx;
    OnSchedulerCallbackFuncPtr m_pfnOnSchedulerCallback;
};

extern "C" size_t netlib_timer_get_size();
extern "C" Timer * netlib_timer_construct(void * pvMem);
extern "C" void * netlib_timer_destroy(Timer * pTimer);
extern "C" size_t netlib_timer_get_tick_count(Timer * pTimer);
extern "C" void netlib_timer_tick(Timer * pTimer, size_t stTickCount);
extern "C" void netlib_timer_flush(Timer * pTimer);
extern "C" void netlib_timer_dispatch_scheduler(Timer * pTimer, Scheduler * pScheduler, size_t stTickCount);
extern "C" void netlib_timer_refresh_scheduler(Timer * pTimer, Scheduler * pScheduler, size_t stTickCount);
extern "C" void netlib_timer_delay_scheduler(Timer * pTimer, Scheduler * pScheduler, size_t stTickCount);
extern "C" void netlib_timer_cancel_scheduler(Timer * pTimer, Scheduler * pScheduler);


//////////////////////////////////////////////////
//
// Udp
//
//////////////////////////////////////////////////

class UdpChannel;
class UdpMulti;
class UdpServer;
class UdpClient;


//////////////////////////////////////////////////
//
// Tcp
//
//////////////////////////////////////////////////

class TcpConnect;
class TcpMulti;
class TcpServer;
class TcpClient;

typedef bool (*OnTcpConnectAttachReadEventFuncPtr)(void * pvCtx, TcpConnect * pConn, int i32Socket, void ** ppvEvent);
typedef void (*OnTcpConnectDetachReadEventFuncPtr)(void * pvCtx, TcpConnect * pConn, int i32Socket, void ** ppvEvent);
typedef bool (*OnTcpConnectAttachWriteEventFuncPtr)(void * pvCtx, TcpConnect * pConn, int i32Socket, void ** ppvEvent);
typedef void (*OnTcpConnectDetachWriteEventFuncPtr)(void * pvCtx, TcpConnect * pConn, int i32Socket, void ** ppvEvent);

typedef void (*OnTcpConnectSubmitReadBufferFuncPtr)(void * pvCtx, TcpConnect * pConn, size_t stExpiredBytes);
typedef void (*OnTcpConnectCaptureReadStreamFuncPtr)(void * pvCtx, TcpConnect * pConn, BufferBlock * pBuf, size_t stBytes);
typedef void (*OnTcpConnectDeliverWriteStreamFuncPtr)(void * pvCtx, TcpConnect * pConn, BufferBlock * pBuf);

typedef bool (*OnTcpServerAttachListenEventFuncPtr)(void * pvCtx, TcpServer * pServer, int i32Socket, void ** ppvEvent);
typedef void (*OnTcpServerDetachListenEventFuncPtr)(void * pvCtx, TcpServer * pServer, int i32Socket, void ** ppvEvent);

typedef void (*OnTcpClientEstablishedConnectFuncPtr)(void * pvCtx, TcpClient * pClient, TcpConnect * pConn);
typedef void (*OnTcpClientEstablishConnectErrorFuncPtr)(void * pvCtx, TcpClient * pClient, TcpConnect * pConn, int error);

struct TcpConnectAdapter
{
    void * m_pvCtx;
    OnTcpConnectAttachReadEventFuncPtr m_pfnOnTcpConnectAttachReadEvent;
    OnTcpConnectDetachReadEventFuncPtr m_pfnOnTcpConnectDetachReadEvent;
    OnTcpConnectAttachWriteEventFuncPtr m_pfnOnTcpConnectAttachWriteEvent;
    OnTcpConnectDetachWriteEventFuncPtr m_pfnOnTcpConnectDetachWriteEvent;
    OnTcpConnectSubmitReadBufferFuncPtr m_pfnOnTcpConnectSubmitReadBuffer;
    OnTcpConnectCaptureReadStreamFuncPtr m_pfnOnTcpConnectCaptureReadStream;
    OnTcpConnectDeliverWriteStreamFuncPtr m_pfnOnTcpConnectDeliverWriteStream;
};

struct TcpServerAdapter
{
    void * m_pvCtx;
    OnTcpServerAttachListenEventFuncPtr m_pfnOnTcpServerAttachListenEvent;
    OnTcpServerDetachListenEventFuncPtr m_pfnOnTcpServerDetachListenEvent;
};

struct TcpClientAdapter
{
    void * m_pvCtx;
    OnTcpConnectAttachWriteEventFuncPtr m_pfnOnTcpConnectAttachWriteEvent;
    OnTcpConnectDetachWriteEventFuncPtr m_pfnOnTcpConnectDetachWriteEvent;
    OnTcpClientEstablishedConnectFuncPtr m_pfnOnTcpClientEstablishedConnect;
    OnTcpClientEstablishConnectErrorFuncPtr m_pfnOnTcpClientEstablishConnectError;
};

typedef TcpConnect * (*OnTcpConnectConstructFuncPtr)(void * pvMem, TcpMulti * pMulti, int i32Socket, TcpConnectAdapter const * pAdapter, char const * pcszIp, uint16_t ui16Port);
typedef void * (*OnTcpConnectDestroyFuncPtr)(TcpConnect * pConn);
typedef void (*OnTcpConnectCloseFuncPtr)(TcpConnect * pConn, int i32Code);

extern "C" size_t netlib_tcp_connect_get_size();
extern "C" TcpConnect * netlib_tcp_connect_construct(void * pvMem, TcpMulti * pMulti, int i32Socket, TcpConnectAdapter const * pAdapter, char const * pcszIp, uint16_t ui16Port);
extern "C" void * netlib_tcp_connect_destroy(TcpConnect * pConn);
extern "C" void netlib_tcp_connect_retain(TcpConnect * pConn);
extern "C" void netlib_tcp_connect_discard(TcpConnect * pConn);
extern "C" void netlib_tcp_connect_stop(TcpConnect * pConn, int i32Code);
extern "C" void netlib_tcp_connect_shutdown(TcpConnect * pConn);
extern "C" void netlib_tcp_connect_submit_read_buffer(TcpConnect * pConn, BufferBlock * pHead, BufferBlock * pTail, size_t stBytes);
extern "C" void netlib_tcp_connect_submit_write_stream(TcpConnect * pConn, BufferBlock * pHead, BufferBlock * pTail, size_t stBytes);
extern "C" BufferBlock * netlib_tcp_connect_get_read_stream(TcpConnect * pConn);
extern "C" BufferBlock * netlib_tcp_connect_get_write_stream(TcpConnect * pConn);
extern "C" ssize_t netlib_tcp_connect_on_read(TcpConnect * pConn);
extern "C" ssize_t netlib_tcp_connect_on_write(TcpConnect * pConn);
extern "C" bool netlib_tcp_connect_on_read_complete(TcpConnect * pConn, ssize_t sstBytes);
extern "C" bool netlib_tcp_connect_on_write_complete(TcpConnect * pConn, ssize_t sstBytes);
extern "C" TcpConnect * netlib_tcp_connect_from_read_event_slot(void ** ppvEvent);
extern "C" TcpConnect * netlib_tcp_connect_from_write_event_slot(void ** ppvEvent);
extern "C" void netlib_tcp_connect_can_write(TcpConnect * pConn);

extern "C" size_t netlib_tcp_server_get_size();
extern "C" TcpServer * netlib_tcp_server_construct(void * pvMem, TcpServerAdapter const * pAdapter);
extern "C" void * netlib_tcp_server_destroy(TcpServer * pServer);
extern "C" void netlib_tcp_server_set_connect_allocator(TcpServer * pServer, void * pvCtx, AcquireFuncPtr pfnAcquire, RecycleFuncPtr pfnRecycle);
extern "C" void netlib_tcp_server_set_connect_constructor(TcpServer * pServer, OnTcpConnectConstructFuncPtr pfnOnTcpConnectConstruct, OnTcpConnectDestroyFuncPtr pfnOnTcpConnectDestroy);
extern "C" void netlib_tcp_server_set_connect_close_hook(TcpServer * pServer, OnTcpConnectCloseFuncPtr pfnOnTcpConnectCloseFunc);
extern "C" void netlib_tcp_server_flush(TcpServer * pServer);
extern "C" void netlib_tcp_server_process(TcpServer * pServer);
extern "C" bool netlib_tcp_server_listen(TcpServer * pServer, char const * pcszIp, uint16_t ui16Port, int i32Backlogs);
extern "C" int netlib_tcp_server_accept(TcpServer * pServer, TcpConnectAdapter const * pAdapter);
extern "C" void netlib_tcp_server_stop(TcpServer * pServer);
extern "C" TcpServer * netlib_tcp_server_from_listen_event_slot(void ** ppvEvent);

extern "C" size_t netlib_tcp_client_get_size();
extern "C" TcpClient * netlib_tcp_client_construct(void * pvMem, TcpClientAdapter const * pAdapter);
extern "C" void * netlib_tcp_client_destroy(TcpClient * pClient);
extern "C" void netlib_tcp_client_set_connect_allocator(TcpClient * pClient, void * pvCtx, AcquireFuncPtr pfnAcquire, RecycleFuncPtr pfnRecycle);
extern "C" void netlib_tcp_client_set_connect_constructor(TcpClient * pClient, OnTcpConnectConstructFuncPtr pfnOnTcpConnectConstruct, OnTcpConnectDestroyFuncPtr pfnOnTcpConnectDestroy);
extern "C" void netlib_tcp_client_set_connect_close_hook(TcpClient * pClient, OnTcpConnectCloseFuncPtr pfnOnTcpConnectCloseFunc);
extern "C" void netlib_tcp_client_flush(TcpClient * pClient);
extern "C" void netlib_tcp_client_process(TcpClient * pClient);
extern "C" TcpConnect * netlib_tcp_client_connect(TcpClient * pClient, TcpConnectAdapter const * pAdapter, char const * pcszIp, uint16_t ui16Port);