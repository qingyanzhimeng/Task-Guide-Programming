#C++ compiler
CXX:=g++
#C++ compiler flags
CXXFLAGS:=-g -Wall -Wextra -std=c++17
#target executable name
TARGET:=tcp_server
SCORES:= tcp_server.cpp main.cpp

$(TARGET): $(SCORES)
	$(CXX)  $^ -o $@

#伪目标	
.PHONY:clean
clean:
	rm -rf $(OBJS) $(TARGET)