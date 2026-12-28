#include "app/memory_policy.h"
#include <stdexcept>
#include <iostream>
int main(){
    using namespace std::chrono;
    using Clock=steady_clock;
    auto t=Clock::time_point{};
    octo_memory::IdleRelease p;
    auto check=[](bool ok){if(!ok)throw std::runtime_error("idle release scheduling");};
    check(!p.due(false,t));
    p.noteWork(t);
    check(!p.due(false,t+milliseconds(749)));
    check(p.due(false,t+milliseconds(750)));
    check(!p.due(false,t+seconds(10)));
    p.noteWork(t+seconds(11));
    check(!p.due(true,t+seconds(12)));
    check(!p.due(false,t+seconds(12)+milliseconds(749)));
    check(p.due(false,t+seconds(12)+milliseconds(750)));
    check(!p.due(false,t+seconds(15)));
    std::cout<<"PASS idle memory release debouncing and one-shot scheduling\n";
}
