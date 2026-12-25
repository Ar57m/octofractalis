#pragma once
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace console {
enum Key { EndOfInput=256, Up, Down, Left, Right, Home, End, Delete, Ignore };

class Terminal {
#ifdef _WIN32
    HANDLE input=GetStdHandle(STD_INPUT_HANDLE),output=GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD oldInput=0;
    int repeated=0,repeatKey=Ignore;
#else
    termios old{};
    static int byte(int timeout=-1){
        if(timeout>=0){
            pollfd p{STDIN_FILENO,POLLIN,0};
            if(poll(&p,1,timeout)<=0)return Ignore;
        }
        unsigned char ch;
        ssize_t n=::read(STDIN_FILENO,&ch,1);
        return n==1?int(ch):EndOfInput;
    }
#endif
public:
    bool active=false;
    Terminal(bool plain=false){
        if(plain)return;
#ifdef _WIN32
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if(!GetConsoleMode(input,&oldInput)||!GetConsoleScreenBufferInfo(output,&info))return;
        DWORD mode=oldInput&~(ENABLE_LINE_INPUT|ENABLE_ECHO_INPUT|ENABLE_PROCESSED_INPUT|ENABLE_VIRTUAL_TERMINAL_INPUT);
        if(!SetConsoleMode(input,mode))return;
#else
        const char* term=std::getenv("TERM");
        if(!isatty(STDIN_FILENO)||!isatty(STDOUT_FILENO)||(term&&std::string(term)=="dumb")||tcgetattr(STDIN_FILENO,&old)!=0)return;
        termios mode=old;
        mode.c_lflag&=~(ICANON|ECHO|ISIG|IEXTEN);
        mode.c_iflag&=~(IXON|IXOFF|ICRNL|INLCR|IGNCR);
        mode.c_cc[VMIN]=1;mode.c_cc[VTIME]=0;
        if(tcsetattr(STDIN_FILENO,TCSANOW,&mode)!=0)return;
#endif
        active=true;
    }
    Terminal(const Terminal&)=delete;
    Terminal& operator=(const Terminal&)=delete;
    ~Terminal(){restore();}
    int width() const {
#ifdef _WIN32
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if(GetConsoleScreenBufferInfo(output,&info))return info.dwSize.X;
#else
        winsize size{};
        if(ioctl(STDOUT_FILENO,TIOCGWINSZ,&size)==0&&size.ws_col)return size.ws_col;
#endif
        return 80;
    }
    bool paint(const std::string& text,size_t cursor){
#ifdef _WIN32
        std::cout<<std::flush;
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if(!GetConsoleScreenBufferInfo(output,&info)||info.dwSize.X<2)return false;
        COORD start{0,info.dwCursorPosition.Y};
        DWORD written=0;
        if(!SetConsoleCursorPosition(output,start)||
           !FillConsoleOutputCharacterA(output,' ',DWORD(info.dwSize.X),start,&written)||
           !SetConsoleCursorPosition(output,start))return false;
        if(!WriteConsoleA(output,text.data(),DWORD(text.size()),&written,nullptr)||written!=text.size())return false;
        return SetConsoleCursorPosition(output,COORD{SHORT(cursor),start.Y})!=0;
#else
        std::cout<<"\r\033[2K"<<text;
        size_t back=text.size()-cursor;
        if(back)std::cout<<"\033["<<back<<"D";
        return bool(std::cout<<std::flush);
#endif
    }
    void restore(){
        if(!active)return;
#ifdef _WIN32
        SetConsoleMode(input,oldInput);
#else
        tcsetattr(STDIN_FILENO,TCSANOW,&old);
#endif
        active=false;
    }
    int key(){
#ifdef _WIN32
        if(repeated>0){--repeated;return repeatKey;}
        INPUT_RECORD r{};DWORD count=0;
        while(ReadConsoleInputW(input,&r,1,&count)&&count){
            if(r.EventType!=KEY_EVENT||!r.Event.KeyEvent.bKeyDown)continue;
            auto& k=r.Event.KeyEvent;int code=Ignore;
            switch(k.wVirtualKeyCode){
                case VK_UP:code=Up;break;case VK_DOWN:code=Down;break;
                case VK_LEFT:code=Left;break;case VK_RIGHT:code=Right;break;
                case VK_HOME:code=Home;break;case VK_END:code=End;break;
                case VK_DELETE:code=Delete;break;case VK_BACK:code=127;break;
                case VK_RETURN:code=13;break;
                default:if(k.uChar.UnicodeChar>0&&k.uChar.UnicodeChar<128)code=k.uChar.UnicodeChar;
            }
            if(code==Ignore)continue;
            repeated=std::max(0,int(k.wRepeatCount)-1);repeatKey=code;return code;
        }
        return EndOfInput;
#else
        int ch=byte();
        if(ch!=27)return ch;
        int prefix=byte(80);
        if(prefix!='['&&prefix!='O')return Ignore;
        std::string seq;
        for(int i=0;i<16;++i){
            int c=byte(80);
            if(c>=256)return Ignore;
            if(c>=0x40&&c<=0x7e){
                switch(c){
                    case 'A':return Up;case 'B':return Down;case 'C':return Right;case 'D':return Left;
                    case 'H':return Home;case 'F':return End;
                    case '~':
                        if(seq=="1"||seq=="7")return Home;
                        if(seq=="4"||seq=="8")return End;
                        if(seq=="3")return Delete;
                }
                return Ignore;
            }
            seq+=char(c);
        }
        return Ignore;
#endif
    }
};

class LineEditor {
    std::vector<std::string> history;
    bool plain=false;
    static bool draw(Terminal& terminal,const char* prompt,const std::string& line,size_t cursor){
        size_t maxWidth=size_t(std::max(5,terminal.width())-1);
        std::string label(prompt);
        if(label.size()+3>maxWidth)label=label.substr(0,maxWidth-3);
        size_t room=maxWidth-label.size();
        size_t start=cursor>=room?cursor-room+1:0;
        std::string visible=line.substr(start,room);
        return terminal.paint(label+visible,label.size()+cursor-start);
    }
    void remember(const std::string& line){
        if(line.empty()||(!history.empty()&&history.back()==line))return;
        if(history.size()>=256)history.erase(history.begin());
        history.push_back(line);
    }
public:
    explicit LineEditor(bool plainInput=false):plain(plainInput){}
    bool read(const char* prompt,std::string& line){
        Terminal terminal(plain);
        if(!terminal.active){
            std::cout<<prompt<<std::flush;
            return bool(std::getline(std::cin,line));
        }
        line.clear();std::string draft;
        size_t cursor=0,index=history.size();
        if(!draw(terminal,prompt,line,cursor)){terminal.restore();plain=true;std::cout<<prompt<<std::flush;return bool(std::getline(std::cin,line));}
        for(;;){
            int k=terminal.key();
            switch(k){
                case EndOfInput:std::cout<<"\r\n";return false;
                case 3:line.clear();std::cout<<"^C\r\n";return true;
                case 4:if(line.empty()){std::cout<<"\r\n";return false;}
                       if(cursor<line.size())line.erase(cursor,1);break;
                case 10:case 13:
                    draw(terminal,prompt,line,line.size());
                    std::cout<<"\r\n"<<std::flush;remember(line);return true;
                case Up:
                    if(index>0){if(index==history.size())draft=line;line=history[--index];cursor=line.size();}break;
                case Down:
                    if(index<history.size()){++index;line=index==history.size()?draft:history[index];cursor=line.size();}break;
                case Left:case 2:if(cursor>0)--cursor;break;
                case Right:case 6:if(cursor<line.size())++cursor;break;
                case Home:case 1:cursor=0;break;
                case End:case 5:cursor=line.size();break;
                case 127:case 8:if(cursor>0)line.erase(--cursor,1);break;
                case Delete:if(cursor<line.size())line.erase(cursor,1);break;
                case 21:line.erase(0,cursor);cursor=0;break;
                case 11:line.erase(cursor);break;
                default:
                    if(k>=32&&k<=126){
                        if(line.size()<4096)line.insert(cursor++,1,char(k));
                        else std::cout<<"\a";
                    }else continue;
            }
            if(!draw(terminal,prompt,line,cursor)){terminal.restore();plain=true;line.clear();std::cout<<"\nConsole editing unavailable; using plain input.\n";return true;}
        }
    }
};
}
