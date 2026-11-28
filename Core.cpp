#include <string>
#include <sstream>
#include <algorithm>
#include <list>

#include "Core.h"
#include "D2Ptrs.h"
//#include "D2Helpers.h"
#include "Helpers.h"
#include "Control.h"
#include "CriticalSections.h"
#include "Console.h"

bool SplitLines(const std::wstring& str, size_t maxWidth, const wchar_t delim, std::list<std::wstring>& lst) {
    using namespace std;
    wstring tmp(str);

    if (str.length() < 1 || maxWidth < 40)
        return false;

    // base case
    if (CalculateTextLen(str.c_str(), Vars.dwConsoleFont).x < maxWidth) {
        lst.push_back(tmp);
        return true;
    }

    int byteIdx = MaxLineFit(str, 0, str.length() + 1, maxWidth);
    wstring ts = str.substr(0, byteIdx);
    uint cmdsize = CalculateTextLen(ts.c_str(), Vars.dwConsoleFont).x;
    int numchars = ts.length();
    int sizechar = (cmdsize + numchars - 1) / numchars;
    int maxLength = (maxWidth + sizechar - 1) / sizechar - 1;

    // byteIdx-1 since std::string::npos indexes from 0
    int pos = tmp.find_last_of(delim, byteIdx - 1);
    if (!pos || pos == string::npos) {
        // Target delimiter was not found, breaking at byteIdx
        wstring ts = tmp.substr(0, byteIdx);
        lst.push_back(ts);
        tmp.erase(0, byteIdx);
    } else {
        // We found the last delimiter before byteIdx
        wstring ts = tmp.substr(0, pos);
        lst.push_back(ts);
        tmp.erase(0, pos);
    }

    return SplitLines(tmp, maxWidth, delim, lst);
}

// Threads queue their prints and the game thread shows a frame's share of them (FlushPrint). A script can queue faster
// than that, so a message a script's call makes (PrintScriptMessage, one queue entry, which may hold several lines)
// that finds this many waiting is dropped and counted, as is every such message after it until the game thread has the
// queue down to half this many; then one notice gives the count. D2BS's other messages are never dropped: the "Script
// X ended" of a flooding script can come while its flood still fills the queue.
static const size_t kMaxQueuedPrints = 2000;

// The caller holds cPrintSection.
static void QueueDroppedNotice() {
    wchar_t notice[160];
    swprintf_s(notice, _countof(notice), L"\xFF" L"c2D2BS\xFF" L"c0 :: Script messages dropped while the print queue was backed up: %I64u",
               Vars.qwPrintsDropped);
    Vars.qPrintBuffer.push(std::wstring(notice));
    Vars.qwPrintsDropped = 0;
}

// Formats into the returned string, with no separate output buffer. VC++ 2010's string keeps room for a terminator
// after its last character, which is where vswprintf_s puts its own. A failed write gives an empty message: the length
// pass counts a U+FFFF in the text, but the write treats it as WEOF and fails. A message ends at its first NUL (a %c of
// 0), because the console and the log read its lines as C strings.
static std::wstring FormatPrintArgs(const wchar_t* szFormat, va_list vaArgs) {
    int len = _vscwprintf(szFormat, vaArgs);
    if (len <= 0)
        return std::wstring();
    std::wstring text(len, L'\0');
    if (vswprintf_s(&text[0], len + 1, szFormat, vaArgs) < 0)
        return std::wstring();
    text.resize(wcslen(text.c_str()));
    return text;
}

void Print(const wchar_t* szFormat, ...) {
    va_list vaArgs;
    va_start(vaArgs, szFormat);
    std::wstring text = FormatPrintArgs(szFormat, vaArgs);
    va_end(vaArgs);

    EnterCriticalSection(&Vars.cPrintSection);
    Vars.qPrintBuffer.push(text);
    LeaveCriticalSection(&Vars.cPrintSection);
}

void PrintScriptMessage(const wchar_t* szFormat, ...) {
    va_list vaArgs;
    va_start(vaArgs, szFormat);
    std::wstring text = FormatPrintArgs(szFormat, vaArgs);
    va_end(vaArgs);

    EnterCriticalSection(&Vars.cPrintSection);
    if (Vars.qwPrintsDropped || Vars.qPrintBuffer.size() >= kMaxQueuedPrints)
        Vars.qwPrintsDropped++;
    else
        Vars.qPrintBuffer.push(text);
    LeaveCriticalSection(&Vars.cPrintSection);
}

bool TakePrintBatch(std::vector<std::wstring>& batch, size_t max) {
    batch.reserve(max);
    if (!TryEnterCriticalSection(&Vars.cPrintSection))
        return false;

    while (batch.size() < max && !Vars.qPrintBuffer.empty()) {
        batch.push_back(std::wstring());
        batch.back().swap(Vars.qPrintBuffer.front());
        Vars.qPrintBuffer.pop();
    }
    // Only the game thread, here, shortens the queue, so the backup ends here whichever thread prints next.
    if (Vars.qwPrintsDropped && Vars.qPrintBuffer.size() <= kMaxQueuedPrints / 2)
        QueueDroppedNotice();

    if (batch.empty() || !Vars.qPrintBuffer.empty()) {
        LeaveCriticalSection(&Vars.cPrintSection);
        return true;
    }
    // A deque keeps the blocks it grew to after its entries are popped, so a take that empties the queue hands that
    // storage to `spent`, freed after the lock is released. Only then: an empty VC++ 2010 deque allocates on
    // construction, so a swap on every call would cost each idle frame an allocation.
    std::queue<std::wstring> spent;
    Vars.qPrintBuffer.swap(spent);
    LeaveCriticalSection(&Vars.cPrintSection);
    return true;
}

void __declspec(naked) __fastcall Say_ASM(DWORD dwPtr) {
    __asm
    {
		POP EAX
		PUSH ECX
		PUSH EAX
		PUSH EBP
		MOV EBP, ESP
		SUB ESP,0x110
		PUSH EBX
		PUSH ESI
		PUSH EDI
		MOV EBX, [EBP+8]
      // MOV EBP, [D2LANG_Say_II]
		JMP D2CLIENT_Say_I
    }
}

void __fastcall Say(const wchar_t* szFormat, ...) {
    va_list vaArgs;
    va_start(vaArgs, szFormat);
    int len = _vscwprintf(szFormat, vaArgs);
    wchar_t* szBuffer = new wchar_t[len + 1];
    vswprintf_s(szBuffer, len + 1, szFormat, vaArgs);
    va_end(vaArgs);

    Vars.bDontCatchNextMsg = TRUE;

    if (*p_D2CLIENT_PlayerUnit) {
        memcpy((wchar_t*)p_D2CLIENT_ChatMsg, szBuffer, (len + 1) * sizeof(wchar_t));

        // The game's chat handler takes Storm's message-handler parameters by address and writes their last two fields
        // (+0x18 and +0x1C) on its way out; a MSG ends at +0x1C, so the block carries the result field as well.
        struct {
            MSG msg;
            LRESULT result;
        } params = {};
        static_assert(sizeof(params) == 0x20, "the chat handler writes up to +0x1C of its parameters");
        params.msg.hwnd = D2GFX_GetHwnd();
        params.msg.message = WM_CHAR;
        params.msg.wParam = VK_RETURN;
        params.msg.lParam = 0x11C0001;
        params.msg.pt.x = 0x79;
        params.msg.pt.y = 0x1;

        Say_ASM((DWORD)&params);

        /*
        Vars.bDontCatchNextMsg = FALSE;
        int len = 6+strlen(szMessage);
        BYTE* pPacket = new BYTE[6+strlen(szMessage)];
        memset(pPacket, 0, len);
        pPacket[0] = 0x15;
        pPacket[1] = 0x01;
        memcpy(pPacket+3, szMessage, len-6);
        D2CLIENT_SendGamePacket(len, pPacket);
        delete [] pPacket;
        */
    }
    // help button and ! ok msg for disconnected
    else if (findControl(CONTROL_BUTTON, 5308, -1, 187, 470, 80, 20) && (!findControl(CONTROL_BUTTON, 5102, -1, 351, 337, 96, 32))) {
        char* lBuffer = UnicodeToAnsi(szBuffer, CP_ACP);
        memcpy((char*)p_D2MULTI_ChatBoxMsg, lBuffer, strlen(lBuffer) + 1);
        D2MULTI_DoChat();
        delete[] lBuffer;
    }

    delete[] szBuffer;
}

bool ClickMap(DWORD dwClickType, int wX, int wY, BOOL bShift, UnitAny* pUnit) {
    // A click can start the player's next animation at once, which loads its graphics through the game's sprite
    // caches: only the game thread may use them unlocked.
    AutoCriticalRoom cRoom;
    if (ClientState() != ClientStateInGame)
        return false;

    POINT Click = {wX, wY};
    if (pUnit) {
        Click.x = D2CLIENT_GetUnitX(pUnit);
        Click.y = D2CLIENT_GetUnitY(pUnit);
    }

    D2COMMON_MapToAbsScreen(&Click.x, &Click.y);

    Click.x -= *p_D2CLIENT_ViewportX;
    Click.y -= *p_D2CLIENT_ViewportY;

    POINT OldMouse = {0, 0};
    OldMouse.x = *p_D2CLIENT_MouseX;
    OldMouse.y = *p_D2CLIENT_MouseY;
    *p_D2CLIENT_MouseX = 0;
    *p_D2CLIENT_MouseY = 0;

    if (pUnit && pUnit != D2CLIENT_GetPlayerUnit() /* && D2CLIENT_FindUnit(pUnit->dwUnitId, pUnit->dwType) && D2CLIENT_UnitTestSelect(pUnit, 0, 0, 0)*/) {
        Vars.dwSelectedUnitId = pUnit->dwUnitId;
        Vars.dwSelectedUnitType = pUnit->dwType;

        Vars.bClickAction = TRUE;

        D2CLIENT_ClickMap(dwClickType, Click.x, Click.y, bShift ? 0x0C : (*p_D2CLIENT_AlwaysRun ? 0x08 : 0));
        D2CLIENT_SetSelectedUnit(NULL);

        Vars.bClickAction = FALSE;
        Vars.dwSelectedUnitId = NULL;
        Vars.dwSelectedUnitType = NULL;
    } else {
        Vars.dwSelectedUnitId = NULL;
        Vars.dwSelectedUnitType = NULL;

        Vars.bClickAction = TRUE;
        D2CLIENT_ClickMap(dwClickType, Click.x, Click.y, bShift ? 0x0C : (*p_D2CLIENT_AlwaysRun ? 0x08 : 0));
        Vars.bClickAction = FALSE;
    }

    *p_D2CLIENT_MouseX = OldMouse.x;
    *p_D2CLIENT_MouseY = OldMouse.y;
    return TRUE;
}

void LoadMPQ(const char* mpq) {
    D2WIN_InitMPQ(mpq, 0, 0, 3000);
    *p_BNCLIENT_XPacKey = *p_BNCLIENT_ClassicKey = *p_BNCLIENT_KeyOwner = NULL;
    // BNCLIENT_DecodeAndLoadKeys();
}

void LoadMPQ(const wchar_t* mpq) {
    char* path = UnicodeToAnsi(mpq);
    LoadMPQ(path);
    delete[] path;
    // BNCLIENT_DecodeAndLoadKeys();
}

int UTF8FindByteIndex(std::string str, int maxutf8len) {
    int utf8len = 0, byteIndex = 0;
    const char* tstr = str.c_str();
    size_t strlen = str.size();

    for (byteIndex = 0; byteIndex < strlen; byteIndex++) {
        if ((tstr[byteIndex] & 0xc0) != 0x80)
            utf8len += 1;

        if (utf8len >= maxutf8len)
            break;
    }

    return byteIndex;
}

int UTF8Length(std::string str) {
    const char* tmp = str.c_str();
    int len = 0;
    while (*tmp)
        len += (*tmp++ & 0xc0) != 0x80;

    return len;
}

int MeasureText(const std::wstring& str, int index) {
    return CalculateTextLen(str.substr(0, index).c_str(), Vars.dwConsoleFont).x;
}

int MaxLineFit(const std::wstring& str, int start_idx, int end_idx, int maxWidth) {
    if (start_idx == end_idx) {
        return MeasureText(str, start_idx) <= maxWidth ? start_idx : -1;
    }

    int mid_idx = start_idx + (end_idx - start_idx) / 2;

    if (maxWidth < MeasureText(str, mid_idx))
        return MaxLineFit(str, start_idx, mid_idx, maxWidth);

    int ret = MaxLineFit(str, mid_idx + 1, end_idx, maxWidth);
    return ret == -1 ? mid_idx : ret;
}