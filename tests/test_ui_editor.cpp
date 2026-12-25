#define SDL_MAIN_HANDLED
#define main octo_ui_main
#include "app/octofractalis-ui.cpp"
#undef main
#include <cassert>
#include <iostream>
int main(){
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.IniFilename=nullptr;io.DisplaySize=ImVec2(800,600);io.DeltaTime=1.0f/60;
    unsigned char* data;int w,h;io.Fonts->GetTexDataAsRGBA32(&data,&w,&h);
    AppState s;s.exact.fractionBits=256;s.exact=exactValues(s);
    ImVec2 other;
    auto frame=[&](bool focus=false){
        ImGui::NewFrame();ImGui::SetNextWindowPos(ImVec2(0,0));ImGui::SetNextWindowSize(ImVec2(500,300));ImGui::Begin("test");
        if(focus)ImGui::SetKeyboardFocusHere();
        EditExact("Center X",s,&ExactSettings::x);
        ImGui::Button("Other");
        auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();other=ImVec2((a.x+b.x)/2,(a.y+b.y)/2);
        ImGui::End();ImGui::Render();
    };
    frame();frame(true);frame();
    io.AddKeyEvent(ImGuiMod_Ctrl,true);io.AddKeyEvent(ImGuiKey_A,true);frame();
    io.AddKeyEvent(ImGuiKey_A,false);io.AddKeyEvent(ImGuiMod_Ctrl,false);frame();
    io.AddInputCharactersUTF8("1e-");frame();
    assert(s.exact.x=="0");
    io.AddInputCharactersUTF8("5");frame();
    assert(s.exact.x=="0");
    io.AddKeyEvent(ImGuiKey_Enter,true);frame();
    io.AddKeyEvent(ImGuiKey_Enter,false);frame();
    assert(s.exact.x=="1e-5");
    frame(true);frame();
    io.AddKeyEvent(ImGuiMod_Ctrl,true);io.AddKeyEvent(ImGuiKey_A,true);frame();
    io.AddKeyEvent(ImGuiKey_A,false);io.AddKeyEvent(ImGuiMod_Ctrl,false);frame();
    io.AddInputCharactersUTF8("1e+");frame();
    io.AddKeyEvent(ImGuiKey_Enter,true);frame();
    io.AddKeyEvent(ImGuiKey_Enter,false);frame();
    assert(s.exact.x=="1e-5");
    frame(true);frame();
    io.AddKeyEvent(ImGuiMod_Ctrl,true);io.AddKeyEvent(ImGuiKey_A,true);frame();
    io.AddKeyEvent(ImGuiKey_A,false);io.AddKeyEvent(ImGuiMod_Ctrl,false);frame();
    io.AddInputCharactersUTF8("-2.5E-12");frame();
    assert(s.exact.x=="1e-5");
    io.AddMousePosEvent(other.x,other.y);frame();
    io.AddMouseButtonEvent(0,true);frame();
    io.AddMouseButtonEvent(0,false);frame();
    assert(s.exact.x=="-2.5E-12");
    std::cout<<"PASS real ImGui scientific notation editing and invalid rollback\n";
    ImGui::DestroyContext();
}
