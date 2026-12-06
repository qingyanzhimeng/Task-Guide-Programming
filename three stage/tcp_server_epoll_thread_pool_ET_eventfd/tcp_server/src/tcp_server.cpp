#include "tcp_server.h"

client_state::client_state(std::string client_ip,std::uint16_t client_port,uint64_t connect_id)
:_client_ip(client_ip)
,_client_port(client_port)
,_connect_id(connect_id)
,_next_request_seq(0)
,_next_response_seq(0)
,_pending()
,_send_buffer()
,_send_offset(0)
{
}
void client_state::client_info_print()//用户信息打印
{
    std::cout<<this->_client_ip<<":"<<this->_client_port;
}

tcp_server::tcp_server(std::string ip,std::uint16_t port)
:_ip(ip)
,_port(port)
,_listen_fd(-1)
,_epoll_fd(-1)
,_event_fd(-1)
,_client_map()
,_completion_queue()
,_stop(true)
,_init_status(false)
,_next_conn_id(0)
{
    //初始化线程池
    try
    {
        this->_thread_pool=std::make_unique<thread_pool>(THREAD_NUM,TASK_NUM);
    }
    catch(...)
    {
        std::cerr <<"thread_pool create failure"<< '\n';
        throw;
    }
    std::cout<<"the thread_pool create success"<<'\n';
    //线程池创建成功,创建listen套接字
    this->_listen_fd=socket(AF_INET,SOCK_STREAM,0);
    if(this->_listen_fd>=0)
    {
        std::cout<<"socket create success"<<'\n';
        //然后开始绑定
        sockaddr_in server_addr;
        server_addr.sin_family=AF_INET;
        //端口号进行转换
        try
        {
            server_addr.sin_port=htons(this->_port);
        }
        catch(...)
        {
            std::cerr<<"htons have error"<<'\n';
            close(this->_listen_fd);
            throw;
        }
        //ip地址进行一个转换
        int ret=inet_pton(AF_INET,this->_ip.c_str(),&server_addr.sin_addr);
        if(ret==1)
        {
            //转换正确
            int ret2=bind(this->_listen_fd,reinterpret_cast<sockaddr*>(&server_addr),static_cast<socklen_t>(sizeof(server_addr)));
            if(ret2==0)
            {
                //绑定成功
                std::cout<<"bind success"<<'\n';
                this->_init_status=true;//可以开始start函数了
                //设置非阻塞io
                if(!this->set_noblock(this->_listen_fd))
                {
                    //设置失败
                    close(this->_listen_fd);
                    throw std::runtime_error("set_noblock set failure");
                }
                //创建epoll实例
                this->_epoll_fd=epoll_create1(EPOLL_CLOEXEC);
                if(this->_epoll_fd>=0)
                {
                    if(this->update_client(this->_listen_fd,EPOLL_CTL_ADD,EPOLLIN|EPOLLET))
                    {
                        //添加成功
                        try
                        {
                            this->_ready_epollfd.resize(EPOLL_EVENT_NUM);
                        }
                        catch(...)
                        {
                            close(this->_listen_fd);
                            close(this->_epoll_fd);
                            throw;
                        }
                        //创建eventfd
                        this->_event_fd=eventfd(0,EFD_NONBLOCK|EFD_CLOEXEC);
                        if(this->_event_fd>=0)
                        {
                            //返回成功,插入到监听epoll 中的interest table中
                            if(!this->update_client(this->_event_fd,EPOLL_CTL_ADD,EPOLLIN|EPOLLET))
                            {
                                int update_client_errno=errno;
                                //添加失败
                                close(this->_listen_fd);
                                close(this->_epoll_fd);
                                close(this->_event_fd);
                                throw std::runtime_error(std::string("update_client have error:")+std::strerror(update_client_errno));
                            }   
                        }
                        else
                        {
                            int eventfd_errno=errno;
                            //添加失败
                            close(this->_listen_fd);
                            close(this->_epoll_fd);
                            throw std::runtime_error(std::string("eventfd have error:")+std::strerror(eventfd_errno));
                        }  
                    }
                    else
                    {
                        int epoll_ctl_errno=errno;
                        //添加失败
                        close(this->_listen_fd);
                        close(this->_epoll_fd);
                        throw std::runtime_error(std::string("epoll_ctl have error:")+std::strerror(epoll_ctl_errno));
                    }
                }
                else
                {
                    int epoll_errno=errno;
                    //设置失败
                    close(this->_listen_fd);
                    throw std::runtime_error(std::string("epoll instance create faiture:")+std::strerror(epoll_errno));
                }
            }
            else
            {
                int bind_errno=errno;
                close(this->_listen_fd);
                throw std::runtime_error(std::string("bind error")+strerror(bind_errno));
            }
        }
        else if(ret==0)
        {
            //格式有问题
            std::cerr<<"inet_pton format error"<<'\n';
            close(this->_listen_fd);
            throw std::runtime_error("inet_pton format error");
        }
        else
        {
            int inet_pton_errno=errno;
            close(this->_listen_fd);
            throw std::runtime_error(std::string("af does not contain a valid address family")+strerror(inet_pton_errno));
        }
    }
    else 
    {
        int socket_errno=errno;
        throw std::runtime_error(std::string("socket create failure")+std::strerror(socket_errno));
    }
}
tcp_server::~tcp_server()
{
    //调用this->stop()
    this->server_end();
    //回收服务线程
    if(this->_server_thread.joinable())
    {
        this->_server_thread.join();
    }
    std::cout<<"_server_thread exit"<<'\n';
    //调用thread_stop的函数,表示线程池可以
    this->_thread_pool->stop_thread_pool();
    //线程池也回收完毕,开始清理,map
    auto it=this->_client_map.begin();
    while(it!=this->_client_map.end())
    {
        close(it->first);
        ++it;
    }
    //然后关闭监听套接字
    if(this->_listen_fd>=0)
        close(this->_listen_fd);
    if(this->_event_fd>=0)
        close(this->_event_fd);
    if(this->_epoll_fd>=0)
        close(this->_epoll_fd);  
}
void tcp_server::start()
{
    //防止重复执行这个start函数
    bool start_status=false;
    {
        std::lock_guard<std::mutex> lg(this->_mutex_stop);
        if(this->_init_status)
        {
            //初始化成功,可以调用start
            start_status=true;
            this->_init_status=false;
        }
    }
    if(start_status)
    {
        //这里可以启动服务线程了
        try
        {
            std::cout<<"the tcp_server start execute"<<'\n';
            this->_stop.store(false);
            this->_server_thread=std::thread(&tcp_server::server_start,this);//服务线程负责io 
        }
        catch(const std::exception& e)
        {
            std::cerr << e.what() << '\n';
            this->_stop.store(true);
        }
    }
    else
    {
        std::cerr<<"The start function is being called repeatedly"<<'\n';
        return ;
    }
}
void tcp_server::server_end()//结束服务函数
{
    //防止重复停止
    bool stop_status=this->_stop.exchange(true);
    if(stop_status)
    {
        std::cerr<<"the stop function is beening called repeatedly"<<'\n';
        return ;
    }
    //唤醒event_fd
    if(!this->notify_event_loop())
    {
        std::cerr<< "notify event loop failed\n";
    }
}

void tcp_server::server_start()//服务开始函数
{
    //开始提供服务
    int ret=listen(this->_listen_fd,10);
    if(ret==0)
    {
        std::cout<<"listen success"<<'\n';
        while(!this->_stop.load())
        {
            int num=epoll_wait(this->_epoll_fd,this->_ready_epollfd.data(),EPOLL_EVENT_NUM,USEC);
            if(num>0)
            {
                //对poll返回的结果进行一个处理
                try
                {
                    this->process_epoll(num);     
                }
                catch(const std::exception& e)
                {
                    std::cerr << e.what() << '\n';
                }
            }
            else if(num==0)
            {
                //表示超时了
                std::cout<<"epoll timeout!"<<'\n';
                continue;
            }
            else
            {
                //出错
                //但是也有可能被信号所打断,所以要进行判断
                int epoll_errno=errno;
                if(epoll_errno==EINTR)
                    continue;
                throw std::runtime_error(std::string("epoll have error")+std::strerror(epoll_errno));
            }
        }
    }
    else 
    {
        int listen_errno=errno;
        throw std::runtime_error(std::string("the tcp_server listen error")+std::strerror(listen_errno));
    }
}
//处理epoll返回的事件
void tcp_server::process_epoll(int num)
{
    for(int i=0;i<num;++i)
    {
        //用局部变量记录fd
        int local_fd=this->_ready_epollfd[i].data.fd;
        uint32_t local_revents=this->_ready_epollfd[i].events;
        if(local_fd==this->_listen_fd)
        {
            if(local_revents&(EPOLLERR|EPOLLHUP))
            {
                this->server_end();
                break;
            }
            if(local_revents&EPOLLIN)
            {
                try
                {  
                    this->process_accept();
                }
                catch(const std::exception& e)
                {
                    std::cerr << e.what() << '\n';
                    continue;
                }
            }
            continue;
        }
        else if(local_fd==this->_event_fd)
        {
            //表示有待完成的事件发生
            this->process_eventfd();
            this->process_completion_queue();
        }
        else
        {
            if(local_revents&EPOLLIN)
            {
                try
                {
                   this->commands_parsing(local_fd);
                }
                catch(...)
                {
                    this->remove_client(local_fd);
                    continue;
                }    
            }
             if(this->_client_map.find(local_fd)==this->_client_map.end())
            {
                //客户端在上一个接收命令的时候已经关闭了
                continue;
            }
            if(local_revents&(EPOLLERR|EPOLLHUP))
            {
                 this->remove_client(local_fd);
                 continue;
            }
            if(local_revents&EPOLLOUT)
            {
                try
                {
                    //处理写
                    this->send_result(local_fd);
                }
                catch(...)
                {
                    this->remove_client(local_fd);
                }   
            }
        }
    }
}
void tcp_server::process_accept()//处理this->listen_fd中的recv
{
    while(true)
    {
        sockaddr_in client_addr;
        socklen_t len=static_cast<socklen_t>(sizeof(client_addr));
        int client_fd=accept(this->_listen_fd,reinterpret_cast<sockaddr*>(&client_addr),&len);
        if(client_fd>=0)
        {
            uint16_t client_port;
            //端口号
            client_port=ntohs(client_addr.sin_port);
            char buff[16];
            const char * client_ip=inet_ntop(AF_INET,&client_addr.sin_addr,buff,static_cast<socklen_t>(sizeof(buff)));
            if(client_ip!=nullptr)
            {
                //转换成功
                client_state new_client(client_ip,client_port,this->_next_conn_id++);
                if(!this->set_noblock(client_fd))
                {
                    close(client_fd);
                    std::cerr<<"set_noblock have error"<<'\n';
                    continue;
                }
                if(!this->add_client(client_fd,std::move(new_client)))
                {
                    close(client_fd);
                    std::cerr<<"add_client function have error"<<'\n';
                    continue;
                }
            }
            else
            {
                //为空
                int inet_ntop_errno=errno;
                close(client_fd);
                std::cerr<<"have a link have a error in the inet_ntop:"<<std::strerror(inet_ntop_errno)<<'\n';
                continue;
            }
        }
        else 
        {
            //用一个变量提前保存这个错误码,防止其他的操作改变了这个错误码的值
            int accept_errno=errno;
            if(accept_errno==EINTR)
            {
                //收到其他信号中断,继续处理
                continue;
            }
            else if(accept_errno==EAGAIN||accept_errno==EWOULDBLOCK)
            {
                //表示本次已经没有要进行accept的新连接了
                break;
            }
            //否则就是真的出错了
            throw std::runtime_error(std::string("accept have error")+std::strerror(accept_errno));
        }
    }
}
void tcp_server::commands_parsing(int client_fd)//命令解析函数以及加入任务队列
{
    //解析命令,这个同样是io线程进行的任务,然后将解析的命令放到std::queue<std::string> _client_task_queue;队列中,由线程池完成任务,然后将结果放到
    //std::queue<std::string> _completion_task_queue;中就行了
    char buffer[1024];
    size_t size=sizeof(buffer);
    auto it=this->_client_map.find(client_fd);
    while(true)
    {
        ssize_t len=recv(client_fd,buffer,size,0);
        if(len>0)
        {
            //拷贝
            it->second._pending.append(buffer,len);
            try
            {
                //边接收数据,边解析数据
                this->get_all_commands(it);
            }
            catch(...)
            {
               std::cerr<<"get_all_commands have error"<<'\n';
               throw;
            }  
        }
        else if(len==0)
        {
            //对方优雅的关闭连接
            this->remove_client(client_fd);
            break;
        }
        else
        {
            //有对应的错误码,判断错误码
            int recv_errno=errno;
            if(recv_errno==EINTR)
                continue;
            if(recv_errno==EAGAIN||recv_errno==EWOULDBLOCK)
                break;
            throw std::runtime_error(std::string("recv have error")+std::strerror(recv_errno));
        }
    }
}
void tcp_server::get_all_commands(std::map<int,client_state>::iterator& it)
{
    //对收到的命令进行一个解析,然后将命令与文件描述符进行一个打包,存储到task_queue中
    for(size_t pos=it->second._pending.find('\n');pos!=std::string::npos;pos=it->second._pending.find('\n'))
    {
        std::string command=it->second._pending.substr(0,pos);
        if(command.size()==0)
        {
            it->second._pending.erase(0,pos+1);
            continue;
        }
        if(command.size()==1&&command.back()=='\r')
        {
            it->second._pending.erase(0,pos+1);
            continue;
        }
        if(command.back()=='\r')
        {
            command.pop_back();
        }
        //判断长度是否符合要求
        if(command.size()<=SIGNAL_COMMAND)
        {
            //命令解析之后,长度也符合预期,就提交一个请求对象request,初始这个请求对象只有两个字段{fd;command},后续可能加入connect_id以及顺序
            //创建一个请求体
            Request request={it->first,it->second._connect_id,it->second._next_request_seq,command};
            bool add_status=this->_thread_pool->add_task(std::bind(&tcp_server::task_process,this,request));
            //查看是否提交成功
            if(!add_status)
            {
                //没有提交成功,给发送it的send_buffer追加server busy
                it->second._pending_response.insert(std::make_pair(it->second._next_request_seq,"server busy\n"));
                //更新可写
                it->second._event|=EPOLLOUT;
                if(!this->update_client(it->first,EPOLL_CTL_MOD,it->second._event))
                {
                    throw std::runtime_error(std::string("update_client error"));
                }
            }
            //更新下一个提交的seq
            it->second._next_request_seq++;
            //移除已经提交的命令
            it->second._pending.erase(0,pos+1);
        }
        else
        {
            throw std::runtime_error(std::string("Command exceeds maximum length limit"));
        }
    }
    size_t length=it->second._pending.size();
    if(!it->second._pending.empty()&&it->second._pending.back()=='\r')
        --length;
    if(length>SIGNAL_COMMAND)
        throw std::runtime_error(std::string("Command exceeds maximum length limit"));
}
void tcp_server::task_process(Request request)//线程池调用的函数,进行一个任务处理
{
    std::string result=this->arith_process(request._command);
    //得到处理结果之后,加入到completion_queue队列中
    {
        std::lock_guard<std::mutex> lg(this->_mutex_completion_queue);
        //创建响应体
        Response reponse={request._fd,request._conn_id,request._seq,request._command+'='+result+'\n'};
        this->_completion_queue.push(reponse);
    }
    if(!this->notify_event_loop())
    {
        std::cerr<< "notify event loop failed\n";
    }
}
void tcp_server::process_completion_queue()
{
    //处理发送io
    //取队列中的数据,然后发送
    while(true)
    {
        Response response;
        {
            std::lock_guard<std::mutex> lg(this->_mutex_completion_queue);
            if(!this->_completion_queue.empty())
            {
                response=this->_completion_queue.front();
                this->_completion_queue.pop();
            }
            else
                break;
        }
        //首先进行一系列判断
        //先判断是否是同一个连接
        auto it=this->_client_map.find(response._fd);
        if(it==this->_client_map.end())
        {
            //之前的连接已经断开了,并且已经移除了map,直接省略这条回复
            continue;
        }
        else
        {
            //找到了但是要判断是不是同一个生命周期的连接
            if(response._conn_id!=it->second._connect_id)
            {
                //这个已经解析的命令的连接已经断开了,并且有新的客户端已经占据了之前连接的fd,不是一个生命周期的,直接忽略
                continue;
            }
            else
            {
                //是同一个连接,也要看是不是当前要进行发送的responce,如果不是就加入到待发送缓冲区中
                if(it->second._next_response_seq!=response._seq)
                {
                    //加入待发送队列
                    it->second._pending_response.insert(std::make_pair(response._seq,response._result));
                    continue;
                }
                else
                {
                    //向发送缓冲区进行一个结果追加
                    it->second._send_buffer+=response._result;
                    //更新下一个要responce的数据
                    ++it->second._next_response_seq;
                }
            }
        }
        auto e=this->_client_map.find(response._fd);
         //然后设置events加上POLLOUT
         e->second._event|=EPOLLOUT;
        if(!this->update_client(e->first,EPOLL_CTL_MOD,e->second._event))
        {
            this->remove_client(e->first);
        }
    }
}
bool tcp_server::send_result(int client_fd)//将结果进行发送
{
    auto it=this->_client_map.find(client_fd);
    if(it==this->_client_map.end())
        throw std::runtime_error("The client fd cannot be found in the client map");
    //更新一次发送缓冲区,看看当前等待发送的数据的序号有没有下一次要进行发送的
    for(auto e=it->second._pending_response.find(it->second._next_response_seq);e!=it->second._pending_response.end();e=it->second._pending_response.find(it->second._next_response_seq))
    {
        //找到了之后,追加发送缓冲区
        it->second._send_buffer+=e->second;
        //移除这个元素
        it->second._pending_response.erase(e);
        ++it->second._next_response_seq;
    }
    //发送数据
    ssize_t len=0;
    while(it->second._send_offset<it->second._send_buffer.size())
    {
        len=send(client_fd,it->second._send_buffer.c_str()+it->second._send_offset,it->second._send_buffer.size()-it->second._send_offset,MSG_NOSIGNAL);
        if(len>0)
        {
            it->second._send_offset+=static_cast<size_t>(len);
            std::cout<<"TCP server has sent "<<len<<" bytes to the client:";
            it->second.client_info_print();
            std::cout<<std::endl;
        }
        else if(len==0)
        {
            throw std::runtime_error(std::string("send 0 Bytes"));
        }
        else 
        {
            int send_errno=errno;
            if(send_errno==EINTR)
                continue;
            if(send_errno==EAGAIN||send_errno==EWOULDBLOCK)
            {
                 break;
            }
               
            throw std::runtime_error(std::string("send have error")+std::strerror(send_errno));
        }
    }
    //判断此次发送是否发送完成,如果没有完成继续设置ready_write_set
    if(it->second._send_offset==it->second._send_buffer.size())
    {
        //发送完毕,如果在master_write_set中就进行一个移除操作
        it->second._event&=~EPOLLOUT;
        if(!this->update_client(it->first,EPOLL_CTL_MOD,it->second._event))
        {
            throw std::runtime_error("update_client error");
        }
        //同时清理用户发送缓冲区
        it->second._send_buffer.clear();
        it->second._send_offset=0;
        return true;
    }
    else
    {
        it->second._event|=EPOLLOUT;
        if(!this->update_client(it->first,EPOLL_CTL_MOD,it->second._event))
        {
            throw std::runtime_error("update_client error");
        }
        return false;
    }
}
std::string tcp_server::arith_process(std::string & real_command)//这个表示对算术进行处理
{
    //对命令进行一个解析,看是否满足算术表达式的协议类型,如果不符合返回一个提醒,本服务器目前没有引入复杂的算术表达式的处理
    //后续可以加上词法分析,语法分析,以及语义分析功能,这样就可以接收一个比较复杂的加减乘除的运算
    std::vector<size_t> pos_vector;
    std::string result;
    pos_vector.push_back(real_command.find('+'));
    pos_vector.push_back(real_command.find('-'));
    pos_vector.push_back(real_command.find('*'));
    pos_vector.push_back(real_command.find('/'));
    //首先先判断是否只有一个操作符,目前的计算器服务器只能做一个简单的运算,只支持加减乘除的操作
    int num=0;
    for(auto &e: pos_vector)
    {
        if(e!=std::string::npos)
            ++num;
    }
    //判断num的数量
    if(num>1)
    {
        return "The expression contains more than one operator";
    }
    for(size_t i=0;i<pos_vector.size();++i)
    {
        if(pos_vector[i]!=std::string::npos)
        {
            //首先获取两个数字
            std::string s_num1=real_command.substr(0,pos_vector[i]);
            std::string s_num2=real_command.substr(pos_vector[i]+1,real_command.size());
            //进行一个简单的判断,判断两个是否全是数字
            double num1;
            double num2;
            try
            {
               num1=std::stod(s_num1);
               num2=std::stod(s_num2);
            }
            catch(const std::exception& e)
            {
                std::cerr << e.what() << '\n';
                //如果抛异常,就将结果改成,传入的数字非法
                result="The number passed in is illegal";
                return result;
            }
            //成功获得两个数字
            double sum;
            switch(i)
            {
                case 0:
                {
                    //加法
                    sum=num1+num2;
                    break;
                }
                 case 1:
                {
                    //减法
                    sum=num1-num2;
                    break;
                }
                 case 2:
                {
                    //乘法
                    sum=num1*num2;
                    break;
                }
                 case 3:
                {
                    //除法
                    if(std::fabs(num2)<EPS)
                    {
                        //这个时候表示为零,除零肯定是不对的
                        result="The divisor cannot be zero";
                        return result;
                    }
                    sum=num1/num2;
                    break;
                }
                default:
                {
                    break;
                }
            }
            result=std::to_string(sum);
            return result;
        }
    }
    result="Parsing failed";
    return result;
}
bool tcp_server::set_noblock(int client_fd)//给这个套接字设置非阻塞
{
    //设置非阻塞IO
    int flags=fcntl(client_fd,F_GETFL,0);
    if(flags==-1)
    {
        std::perror("F_GETFL error");
        return false ;
    }
    int ret=fcntl(client_fd,F_SETFL,flags|O_NONBLOCK);
    if(ret==-1)
    {
        std::perror("F_SETFL error");
        return false ;
    }
    std::cout<<"set the client_fd:"<<client_fd<<" nonblock success"<<'\n';
    return true;
}
bool tcp_server::remove_client(int fd)//移除fd,包括移除client_map master_read/write_set 更新最大max_fd 以及close(fd)
{
    //首先判断fd是否在map_client中
    auto it=this->_client_map.find(fd);
    if(it==this->_client_map.end())
    {
        return false;
    }
    //存在于map中
    std::cout<<"Disconnected from the user"<<'\n';
    std::cout<<"The user is :";
    it->second.client_info_print();
    std::cout<<"=>FD:"<<fd;
    std::cout<<'\n';
    bool epoll_status=this->update_client(fd,EPOLL_CTL_DEL,0);
    this->_client_map.erase(fd);
    close(fd);
    return epoll_status;
}
bool tcp_server::add_client(int fd,client_state && client)//添加fd,添加master_read_set 以及更新max_fd
{
    auto [it,ok]=this->_client_map.try_emplace(fd,std::move(client));
    if(!ok)
    {
        //插入失败
        return false;
    }
    it->second._event=EPOLLIN|EPOLLET;
    if(!this->update_client(fd,EPOLL_CTL_ADD,it->second._event))
    {
        //插入失败要把之前做的工作给撤销
        this->_client_map.erase(fd);
        return false;
    }
    std::cout<<"A new user has connected to the server"<<'\n';
    std::cout<<"The new user is :";
    it->second.client_info_print();
    std::cout<<"=>FD:"<<fd;
    std::cout<<'\n';
    return true;
}

bool tcp_server::update_client(int client_fd,int op,uint32_t event)//新增或者删除epoll实例中的fd,以及对fd进行event修改
{
    int ret=-1;
    if(op==EPOLL_CTL_DEL)
    {
        ret=epoll_ctl(this->_epoll_fd,op,client_fd,nullptr);
    }
    else
    {
        //将client_fd添加到内核interest fd中
        epoll_data_t user_data;
        user_data.fd=client_fd;
        epoll_event user_event{event,user_data};
        ret=epoll_ctl(this->_epoll_fd,op,client_fd,&user_event);
    }
    return ret==0?true:false;
}
//下面是事件eventfd的处理逻辑
bool tcp_server::notify_event_loop()//更新计数器,将计数器加一
{
    uint64_t count=1;
    while(true)
    {
        //写入成功
        auto e=write(this->_event_fd,&count,sizeof(count));
        if(e==sizeof(count))
        {
            return true;
        }
        else
        {
            int write_errno=errno;
            if(write_errno==EINTR)
                continue;
            if(write_errno==EAGAIN||write_errno==EWOULDBLOCK)
                break;
            return false;
        }
    }
    return true;
}
bool tcp_server::process_eventfd()//更新计数器,将计数器归零
{
    uint64_t count=0;
    while(true)
    {
        //写入成功
        auto e=read(this->_event_fd,&count,sizeof(count));
        if(e==sizeof(count))
        {
            return true;
        }
        else
        {
            int write_errno=errno;
            if(write_errno==EINTR)
                continue;
            if(write_errno==EAGAIN||write_errno==EWOULDBLOCK)
                break;
            return false;
        }
    }
    return true;
}