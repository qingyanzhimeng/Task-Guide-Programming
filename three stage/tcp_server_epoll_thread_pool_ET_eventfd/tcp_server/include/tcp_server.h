#pragma once
#include "thread_pool.h"
#include <string>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <thread>
#include <mutex>
#include <map>
#include <queue>
#include <memory>
#include <cstdint>
#include <cstring>
#include <unistd.h>
#include <netinet/in.h>
#include <cmath>
#include <fcntl.h>
#include <vector>
#include <iostream>
#include <stdexcept>
#include <atomic>
#include <functional>
#include <sys/eventfd.h>
#include <sys/epoll.h>
#define THREAD_NUM 4 //线程池的线程个数
#define TASK_NUM 5   //任务队列的大小
#define USEC -1 //表示毫秒
#define SIGNAL_COMMAND 1024 //单条命令的最大长度
#define EPOLL_EVENT_NUM 1024
constexpr double EPS = 1e-9;


//这个表示发起的请求
struct Request
{
    int _fd;//文件描述符
    uint64_t _conn_id;//连接标识,表示本次的生命周期
    uint64_t _seq;//表示请求的序号
    std::string _command;//需要请求解析的命令 
};
//表示表示经过Worker处理之后得到的结果
struct Response
{
    int _fd;//文件描述符
    uint64_t _conn_id;//连接标识,表示本次的生命周期
    uint64_t _seq;//表示发送的序号
    std::string _result;//需要请求解析的命令 
};

//该类与可以与文件描述符在map中建立一个映射关系
class client_state
{
public:
client_state(std::string client_ip,std::uint16_t client_port,uint64_t connect_id);
void client_info_print();//用户信息打印
private:
std::string _client_ip; //用户的ip以及端口号
std::uint16_t _client_port;
public:
uint64_t _connect_id;//连接id
uint64_t _next_request_seq;//表示下一个请求所分配的序号
uint64_t _next_response_seq;//表示下一个要发送的序号
std::string _pending;//待解析的命令
std::string _send_buffer;//等待发送的信息
size_t _send_offset;//等待发送信息的偏移量
std::map<uint64_t,std::string> _pending_response;//这个表示等待发送的数据
uint32_t _event;
};

//能够处理简单的加减乘除的tcp_server服务器
class tcp_server
{
public:
tcp_server(std::string ip="0.0.0.0",std::uint16_t port=8080);
tcp_server(const tcp_server& _tcp_server)=delete;
tcp_server& operator=(const tcp_server& _tcp_server)=delete;
~tcp_server();
void start();
void server_start();//服务开始函数
void server_end();//结束服务函数
void commands_parsing(int client_fd);//命令解析函数以及加入任务队列
void get_all_commands(std::map<int,client_state>::iterator& it);//获得所有的命令,插入到任务队列中
void task_process(Request request);//线程池调用的函数,进行一个任务处理
void process_epoll(int num);//对从epoll_wait返回的fd进行一个处理
void process_accept();//处理this->listen_fd中的accept中的队列中的连接用户
std::string arith_process(std::string & real_command);//这个表示对算术进行处理
bool send_result(int client_fd);//将结果进行发送
bool set_noblock(int client_fd);//给这个套接字设置非阻塞
void process_completion_queue();//处理completion_queue 中的发送任务
bool remove_client(int fd);//移除fd,包括移除client_map 以及close(fd),删除内核中的interest_fd
bool add_client(int fd,client_state && client);//添加fd到client_map,给epoll_ctl注册事件(将fd添加到内核interest_fd中)
bool update_client(int client_fd,int op,uint32_t event);//通过传入的client_fd,先从client_map中找到client,然后根据op以及event调用epoll_ctl
bool notify_event_loop();//更新计数器,将计数器加一
bool process_eventfd();//更新计数器,将计数器归零
private:
std::unique_ptr<thread_pool> _thread_pool;//线程池
std::string _ip;
std::uint16_t _port;
int _listen_fd;//监听套接字
int _epoll_fd;//epoll实例对应的fd
int _event_fd;//用于跨线程唤醒EventLoop的事件通知fd
std::map<int,client_state> _client_map;//存放已经连接的客户端的信息
std::queue<Response> _completion_queue;//这个表示Worker已经处理之后的任务
std::mutex _mutex_completion_queue;//对_completion_queue进行互斥访问
std::mutex _mutex_stop;//这个是对_stop进行一个阻塞处理的锁
std::atomic<bool> _stop;//表示tcp_server是否停止的一个标识
bool _init_status;//表示tcp_server 是否初始化的一个标识
std::thread _server_thread;//服务线程
uint64_t _next_conn_id;//这个表示连接id,表示一次连接的生命周期,目前先用一个无符号64位整型来表示
std::vector<epoll_event> _ready_epollfd;//这个是对fd的事件监视进行维护的数组
};