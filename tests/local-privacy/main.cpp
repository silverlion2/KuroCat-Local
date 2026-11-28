#include <cmath>
#include <iostream>
#include <stdexcept>
#include "../../shared/LocalPrivacy.hpp"
#include "../../windows/src/LocalPaths.hpp"
#include "../../windows/src/InputEngine.hpp"
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
bool almostEqual(double a,double b){return std::abs(a-b)<0.00001;}
int main(){
    TypingActivity a;
    a.tick(0);a.tick(100);
    require(almostEqual(a.activeSeconds(),0),"idle startup");
    a.signalTyping(100);a.tick(101);
    require(almostEqual(a.activeSeconds(),1),"active interval");
    a.signalTyping(101);a.tick(200);
    require(almostEqual(a.activeSeconds(),3),"long idle gap cap");
    require(almostEqual(a.idleSeconds(200),99),"idle duration");
    a.signalTyping(201);a.pause(201.5);a.tick(1000);
    require(almostEqual(a.activeSeconds(),3.5),"pause excludes time");
    a.signalTyping(1001);a.tick(1001.5);
    require(almostEqual(a.activeSeconds(),4),"resume excludes idle");
    TypingActivity fresh;
    require(almostEqual(fresh.activeSeconds(),0),"session resets");
    require(!isLocalFilesystemPath(L"\\\\server\\share\\skin.kurocat"),"UNC");
    require(!isLocalFilesystemPath(L"https://example.invalid/skin"),"URL");
    require(!isLocalFilesystemPath(L"\\\\?\\UNC\\server\\share"),"device UNC");
    require(!isLocalFilesystemPath(L"C:\\file:stream"),"alternate stream");
    require(!isLocalFilesystemPath(L"C:relative"),"relative drive path");
    HWND window=CreateWindowExW(0,L"STATIC",L"KuroCat Local test",0,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    require(window!=nullptr,"test window");
    InputEngine input;
    require(input.registerRawInput(window),"register input");
    UINT count=0;
    require(GetRegisteredRawInputDevices(nullptr,&count,sizeof(RAWINPUTDEVICE))==0 && count>=2,"input registered");
    input.setPaused(true);
    count=0;GetRegisteredRawInputDevices(nullptr,&count,sizeof(RAWINPUTDEVICE));
    require(count==0 && input.activeKeys.empty(),"pause unregisters all devices and clears anonymous state");
    input.setPaused(false);
    count=0;GetRegisteredRawInputDevices(nullptr,&count,sizeof(RAWINPUTDEVICE));
    require(count>=2,"resume re-registers devices");
    input.setPaused(true);
    DestroyWindow(window);
    std::cout<<"PASS: typing duration, idle, pause/resume, session reset, network path rejection\n";
}
