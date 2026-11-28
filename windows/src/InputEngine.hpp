#pragma once
#define NOMINMAX
#include <windows.h>
#include <unordered_set>
#include <unordered_map>
#include <vector>
#include <functional>
#include <algorithm>
#include <chrono>
#include <string>
#include <cwctype>
#include "KeyMap.hpp"
#include "../../shared/LocalPrivacy.hpp"

inline double nowSeconds() {
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// Local-only input adapter. Real keyboard codes are never mapped, queued, logged,
// displayed or persisted. Renderer keys below are fabricated animation slots.
class InputEngine {
public:
    std::unordered_set<PhysicalKey> activeKeys;
    std::vector<PhysicalKey> pressedOrder;
    bool leftMouseDown=false, rightMouseDown=false, otherMouseDown=false;
    double lastMouseMoveTime=0.0, lastMouseClickTime=0.0, lastKeyActivityTime=0.0;
    POINT lastCursorPos={0,0};
    Pt mouseVelocity={0.0f,0.0f};
    float rawDeltaAccumX=0.0f, rawDeltaAccumY=0.0f;
    const int totalKeystrokesToday=0; // renderer compatibility; never collected
    bool isRawInputRegistered=false;
    static constexpr UINT WM_HOOK_KEY_EVENT=WM_APP+61;
    std::function<void(PhysicalKey)> onKeyDown, onKeyUp;
    std::function<void(int,bool)> onMouseClick;

    ~InputEngine() { unregisterRawInput(); }
    void installKeyboardHook(HWND=nullptr) {} // no low-level keyboard hook in this fork
    void uninstallKeyboardHook() { unregisterRawInput(); }
    void drainHookEvents() {} // no event queue
    bool isPaused() const { return paused_; }
    void setPaused(bool paused) {
        if (paused_==paused) return;
        paused_=paused;
        activity_.pause(nowSeconds());
        resetAllState();
        if (paused) unregisterRawInput();
        else if (targetHwnd_) registerRawInput(targetHwnd_);
    }
    bool registerRawInput(HWND hwnd) {
        targetHwnd_=hwnd;
        if (paused_) return false;
        RAWINPUTDEVICE rid[3]={};
        const USHORT pages[3]={0x01,0x01,0x0D};
        const USHORT usages[3]={0x06,0x02,0x02};
        for(int i=0;i<3;++i) {rid[i].usUsagePage=pages[i];rid[i].usUsage=usages[i];rid[i].dwFlags=RIDEV_INPUTSINK;rid[i].hwndTarget=hwnd;}
        isRawInputRegistered=RegisterRawInputDevices(rid,3,sizeof(RAWINPUTDEVICE))!=FALSE;
        if(!isRawInputRegistered) isRawInputRegistered=RegisterRawInputDevices(rid,2,sizeof(RAWINPUTDEVICE))!=FALSE;
        refreshTabletPresence(nowSeconds());
        GetCursorPos(&lastCursorPos);
        return isRawInputRegistered;
    }
    void resetAllState() {
        activeKeys.clear(); pressedOrder.clear();
        leftMouseDown=rightMouseDown=otherMouseDown=false;
        rawDeltaAccumX=rawDeltaAccumY=0.0f;mouseVelocity={0.0f,0.0f};
        pulseUntil_=0.0;previousHeldCount_=0;
        GetCursorPos(&lastCursorPos);
    }
    static bool isMouseButtonsSwapped(){return GetSystemMetrics(SM_SWAPBUTTON)!=0;}
    double secondsSinceRawKeyboard(double now)const{return lastRawKbTime_>0.0?now-lastRawKbTime_:1e9;}
    int currentKPM()const{return 0;} // no keystroke count or per-key timing history
    double typingActiveSeconds()const{return activity_.activeSeconds();}
    double typingIdleSeconds()const{return activity_.idleSeconds(nowSeconds());}
    void invalidateDeviceCache(){verifiedPenDeviceCache_.clear();}

    bool isTabletConnected() const {
        if (tabletHardwareFound_) return true;
        if (lastTabletEventTime_ <= 0.0) return false;
        double now = nowSeconds();
        if (now - lastTabletEventTime_ >= 20.0) return false;
        // If no external physical tablet is connected and regular mouse input resumed, return cleanly to mouse
        if (lastRegularMouseEventTime_ > lastTabletEventTime_ + 1.2) return false;
        return true;
    }

    static bool isKnownTabletVid(DWORD vid) {
        switch (vid) {
            case 0x056A: // Wacom
            case 0x256C: // Huion / Gaomon
            case 0x28BD: // XP-Pen / UGEE
            case 0x5543: // UC-Logic / UGEE
            case 0x2FEB: // Veikk
            case 0x2179: // Hanvon
            case 0x33F8: // Xencelabs
            case 0x2FBB: // Parblo
                return true;
            default: return false;
        }
    }

    static bool isExcludedNonTabletVid(DWORD vid) {
        switch (vid) {
            case 0x05AC: // Apple USB
            case 0x004C: // Apple Bluetooth (Magic Trackpad)
            case 0x1B96: // N-Trig built-in laptop touchscreen
            case 0x045E: // Microsoft Surface built-in digitizer
            case 0x06CB: // Synaptics Precision Touchpad
            case 0x04F3: // ELAN laptop touchpad/touchscreen
            case 0x0488: // Cirque touchpad
            case 0x27C6: // Goodix touchscreen
            case 0x222A: // ILI Technology touchscreen
                return true;
            default: return false;
        }
    }

    static bool isExternalPhysicalDevicePath(HANDLE hDevice) {
        UINT nameLen = 0;
        if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, nullptr, &nameLen) != 0 || nameLen == 0) {
            return false;
        }
        std::wstring path(nameLen, L'\0');
        if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, path.data(), &nameLen) == (UINT)-1) {
            return false;
        }
        for (wchar_t& ch : path) ch = (wchar_t)towupper(ch);
        // Reject virtual / root-enumerated / ACPI / I2C built-in laptop digitizers & remote-desktop virtual HIDs
        if (path.find(L"ROOT#") != std::wstring::npos ||
            path.find(L"ACPI#") != std::wstring::npos ||
            path.find(L"SWD#") != std::wstring::npos ||
            path.find(L"VIRTUAL") != std::wstring::npos ||
            path.find(L"VHID") != std::wstring::npos ||
            path.find(L"RDP_") != std::wstring::npos ||
            path.find(L"I2C") != std::wstring::npos) {
            return false;
        }
        if (path.find(L"VEN_") != std::wstring::npos && path.find(L"USB#") == std::wstring::npos) {
            return false;
        }
        return (path.find(L"USB#") != std::wstring::npos ||
                path.find(L"VID_") != std::wstring::npos ||
                path.find(L"BTH") != std::wstring::npos);
    }

    static bool isExternalTabletDevice(HANDLE hDevice) {
        RID_DEVICE_INFO info = {};
        info.cbSize = sizeof(info);
        UINT cb = sizeof(info);
        if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICEINFO, &info, &cb) == (UINT)-1) return false;
        if (info.dwType != RIM_TYPEHID) return false;
        if (isExcludedNonTabletVid(info.hid.dwVendorId)) return false;
        if (!isExternalPhysicalDevicePath(hDevice)) return false;
        // Known dedicated graphics tablet vendor: require Digitizer (0x0D) or vendor-specific (>= 0xFF00) interface
        if (isKnownTabletVid(info.hid.dwVendorId)) {
            return info.hid.usUsagePage == 0x0D || info.hid.usUsagePage >= 0xFF00;
        }
        // Unknown external USB/BT vendor: require EXPLICIT Pen usage (0x02) — NEVER generic Digitizer (0x01) / TouchScreen (0x04) / TouchPad (0x05)
        return info.hid.usUsagePage == 0x0D && info.hid.usUsage == 0x02;
    }

    static bool isVerifiedPenEventDevice(HANDLE hDevice) {
        RID_DEVICE_INFO info = {};
        info.cbSize = sizeof(info);
        UINT cb = sizeof(info);
        if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICEINFO, &info, &cb) == (UINT)-1) return false;
        if (info.dwType != RIM_TYPEHID) return false;
        if (info.hid.usUsagePage != 0x0D || info.hid.usUsage != 0x02) return false;
        UINT nameLen = 0;
        if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, nullptr, &nameLen) == 0 && nameLen > 0) {
            std::wstring path(nameLen, L'\0');
            if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, path.data(), &nameLen) != (UINT)-1) {
                for (wchar_t& ch : path) ch = (wchar_t)towupper(ch);
                if (path.find(L"ROOT#") != std::wstring::npos ||
                    path.find(L"VIRTUAL") != std::wstring::npos ||
                    path.find(L"VHID") != std::wstring::npos ||
                    path.find(L"RDP_") != std::wstring::npos) {
                    return false;
                }
            }
        }
        return true;
    }

    void refreshTabletPresence(double now) {
        lastTabletScanTime_ = now;
        UINT numDevices = 0;
        if (GetRawInputDeviceList(nullptr, &numDevices, sizeof(RAWINPUTDEVICELIST)) != 0 || numDevices == 0) {
            tabletHardwareFound_ = false;
            return;
        }
        std::vector<RAWINPUTDEVICELIST> list(numDevices);
        if (GetRawInputDeviceList(list.data(), &numDevices, sizeof(RAWINPUTDEVICELIST)) == (UINT)-1) {
            tabletHardwareFound_ = false;
            return;
        }
        bool found = false;
        for (UINT i = 0; i < numDevices; ++i) {
            if (list[i].dwType != RIM_TYPEHID) continue;
            if (isExternalTabletDevice(list[i].hDevice)) {
                found = true;
                break;
            }
        }
        tabletHardwareFound_ = found;
    }

    void handleRawInput(LPARAM lParam) {
        if (paused_) return;
        UINT size = 0;
        if (GetRawInputData((HRAWINPUT)lParam, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER)) != 0 || size == 0 || size > 65536) {
            return;
        }
        // Gaming mice can post 1000–8000 WM_INPUT/s: avoid a heap allocation per message.
        alignas(8) BYTE stackBuf[256];
        std::vector<BYTE> heapBuf;
        BYTE* data = stackBuf;
        if (size > sizeof(stackBuf)) {
            heapBuf.resize(size);
            data = heapBuf.data();
        }
        struct EraseBuffer {
            BYTE* data;
            UINT size;
            ~EraseBuffer() { SecureZeroMemory(data, size); }
        } erase{data, size};
        if (GetRawInputData((HRAWINPUT)lParam, RID_INPUT, data, &size, sizeof(RAWINPUTHEADER)) != size) {
            return;
        }

        const RAWINPUT* raw = reinterpret_cast<const RAWINPUT*>(data);
        if (raw->header.dwType == RIM_TYPEKEYBOARD) {
            // Consume only make/break activity, never VKey or MakeCode.
            if ((raw->data.keyboard.Flags & RI_KEY_BREAK) == 0) signalAnonymousTyping();
            SecureZeroMemory(data, size);
        } else if (raw->header.dwType == RIM_TYPEMOUSE) {
            const RAWMOUSE& m = raw->data.mouse;
            double now = nowSeconds();
            lastRawMouseTime_ = now;
            if ((m.usFlags & MOUSE_MOVE_ABSOLUTE) == 0 && (m.lLastX != 0 || m.lLastY != 0)) {
                rawDeltaAccumX += (float)m.lLastX;
                rawDeltaAccumY += (float)m.lLastY;
                lastMouseMoveTime = now;
                lastRegularMouseEventTime_ = now;
            }
            if (m.usButtonFlags != 0) lastRegularMouseEventTime_ = now;
            bool swapped = isMouseButtonsSwapped();
            int primaryBtn = swapped ? 1 : 0;
            int secondaryBtn = swapped ? 0 : 1;
            auto recordBtnTime = [&](int btn) {
                if (btn == 0) lastRawLeftBtnTime_ = now;
                else lastRawRightBtnTime_ = now;
            };
            if (m.usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN)   { recordBtnTime(primaryBtn);   updateMouseButton(primaryBtn, true); }
            if (m.usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP)     { recordBtnTime(primaryBtn);   updateMouseButton(primaryBtn, false); }
            if (m.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN)  { recordBtnTime(secondaryBtn); updateMouseButton(secondaryBtn, true); }
            if (m.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_UP)    { recordBtnTime(secondaryBtn); updateMouseButton(secondaryBtn, false); }
            if (m.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN) { lastRawOtherBtnTime_ = now;  updateMouseButton(2, true); }
            if (m.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_UP)   { lastRawOtherBtnTime_ = now;  updateMouseButton(2, false); }
            if (m.usButtonFlags & RI_MOUSE_WHEEL)              lastMouseMoveTime = now;
        } else if (raw->header.dwType == RIM_TYPEHID) {
            if (raw->data.hid.dwSizeHid > 0 && raw->data.hid.dwCount > 0) {
                HANDLE hDev = raw->header.hDevice;
                auto it = verifiedPenDeviceCache_.find(hDev);
                bool isPen = false;
                if (it != verifiedPenDeviceCache_.end()) {
                    isPen = it->second;
                } else {
                    if (verifiedPenDeviceCache_.size() > 64) verifiedPenDeviceCache_.clear();
                    isPen = isVerifiedPenEventDevice(hDev);
                    verifiedPenDeviceCache_[hDev] = isPen;
                }
                if (isPen) {
                    double now = nowSeconds();
                    lastTabletEventTime_ = now;
                    lastMouseMoveTime = now;
                }
            }
        }
    }

    /// Called at 60Hz from main loop to compute smooth cursor velocity (works in desktop & locked-cursor games!).
    void pollMouse(float dt) {
        double now = nowSeconds();
        activity_.tick(now);
        if (paused_) return;
        pollAnonymousTyping(now);
        if (now - lastTabletScanTime_ > 2.5) {
            refreshTabletPresence(now);
        }
        POINT cur = lastCursorPos;
        GetCursorPos(&cur);
        float dx = (float)(cur.x - lastCursorPos.x);
        float dy = (float)(cur.y - lastCursorPos.y);
        lastCursorPos = cur;

        // If cursor is locked by a game (dx==0, dy==0), fall back to raw mouse hardware deltas!
        if (std::fabs(dx) < 0.5f && std::fabs(dy) < 0.5f && (std::fabs(rawDeltaAccumX) > 0.5f || std::fabs(rawDeltaAccumY) > 0.5f)) {
            dx = rawDeltaAccumX;
            dy = rawDeltaAccumY;
        }
        rawDeltaAccumX = 0.0f;
        rawDeltaAccumY = 0.0f;

        float dist = std::hypot(dx, dy);
        if (dist > 0.4f && dt > 0.001f) {
            lastMouseMoveTime = nowSeconds();
            mouseVelocity.x = dx / dt;
            mouseVelocity.y = dy / dt;
        } else {
            mouseVelocity.x *= 0.82f;
            mouseVelocity.y *= 0.82f;
        }

        now = nowSeconds();
        // Keep the original mouse fallback, without any keyboard key table.
        bool swapped = isMouseButtonsSwapped();
        int primaryVk = swapped ? VK_RBUTTON : VK_LBUTTON;
        int secondaryVk = swapped ? VK_LBUTTON : VK_RBUTTON;
        if (leftMouseDown) {
            bool lDown = (GetAsyncKeyState(primaryVk) & 0x8000) != 0;
            if (!lDown && (now - lastRawLeftBtnTime_) > 0.20) updateMouseButton(0, false);
        } else if ((now - lastRawMouseTime_) > 0.25 && (GetAsyncKeyState(primaryVk) & 0x8000) != 0) {
            updateMouseButton(0, true);
        }
        if (rightMouseDown) {
            bool rDown = (GetAsyncKeyState(secondaryVk) & 0x8000) != 0;
            if (!rDown && (now - lastRawRightBtnTime_) > 0.20) updateMouseButton(1, false);
        } else if ((now - lastRawMouseTime_) > 0.25 && (GetAsyncKeyState(secondaryVk) & 0x8000) != 0) {
            updateMouseButton(1, true);
        }
        if (otherMouseDown) {
            bool mDown = ((GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0)
                      || ((GetAsyncKeyState(VK_XBUTTON1) & 0x8000) != 0)
                      || ((GetAsyncKeyState(VK_XBUTTON2) & 0x8000) != 0);
            if (!mDown && (now - lastRawOtherBtnTime_) > 0.20) updateMouseButton(2, false);
        } else if ((now - lastRawMouseTime_) > 0.25 && (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0) {
            updateMouseButton(2, true);
        }

    }


private:
    HWND targetHwnd_=nullptr;
    bool paused_=false, alternateLane_=false;
    unsigned previousHeldCount_=0;
    double pulseUntil_=0.0;
    TypingActivity activity_;
    std::unordered_map<HANDLE,bool> verifiedPenDeviceCache_;
    double lastRawKbTime_=0.0,lastRawMouseTime_=0.0,lastRawLeftBtnTime_=0.0,lastRawRightBtnTime_=0.0,lastRawOtherBtnTime_=0.0;
    bool tabletHardwareFound_=false;
    double lastTabletEventTime_=0.0,lastRegularMouseEventTime_=0.0,lastTabletScanTime_=0.0;

    void unregisterRawInput(){
        if(!isRawInputRegistered)return;
        RAWINPUTDEVICE rid[3]={};
        const USHORT pages[3]={0x01,0x01,0x0D},usages[3]={0x06,0x02,0x02};
        for(int i=0;i<3;++i){rid[i].usUsagePage=pages[i];rid[i].usUsage=usages[i];rid[i].dwFlags=RIDEV_REMOVE;}
        RegisterRawInputDevices(rid,3,sizeof(RAWINPUTDEVICE));
        isRawInputRegistered=false;
    }
    void signalAnonymousTyping(){
        if(paused_)return;
        const double now=nowSeconds();lastRawKbTime_=lastKeyActivityTime=now;
        activity_.signalTyping(now);pulseUntil_=now+0.12;alternateLane_=!alternateLane_;
    }
    void pollAnonymousTyping(double now){
        // Only a clamped count survives this loop, never identities or a key bitmap.
        unsigned held=0;
        for(int vk=VK_BACK;vk<=0xFE;++vk) if((GetAsyncKeyState(vk)&0x8000)!=0) ++held;
        held=std::min(held,4u);
        if(held>previousHeldCount_) signalAnonymousTyping();
        previousHeldCount_=held;
        unsigned count=std::max(held,now<pulseUntil_?1u:0u);
        const PhysicalKey slots[4]={PhysicalKey::F,PhysicalKey::J,PhysicalKey::A,PhysicalKey::L};
        std::unordered_set<PhysicalKey> desired;
        for(unsigned i=0;i<count;++i) desired.insert(slots[(i+(alternateLane_?1:0))%4]);
        for(PhysicalKey key:activeKeys) if(!desired.count(key)&&onKeyUp)onKeyUp(key);
        const auto old=activeKeys;activeKeys=desired;
        pressedOrder.clear();
        for(PhysicalKey key:slots)if(desired.count(key)){pressedOrder.push_back(key);if(!old.count(key)&&onKeyDown)onKeyDown(key);}
    }
    void updateMouseButton(int button, bool isDown) {
        bool prev = false;
        if (button == 0) { prev = leftMouseDown; leftMouseDown = isDown; }
        else if (button == 1) { prev = rightMouseDown; rightMouseDown = isDown; }
        else { prev = otherMouseDown; otherMouseDown = isDown; }

        if (prev != isDown) {
            double now = nowSeconds();
            lastMouseMoveTime = now;
            if (isDown) lastMouseClickTime = now;
            if (onMouseClick) onMouseClick(button, isDown);
        }
    }
};
