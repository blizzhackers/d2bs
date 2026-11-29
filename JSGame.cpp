// rand_s (my_rand) is declared only when this precedes the first <stdlib.h> include of the translation unit.
#define _CRT_RAND_S
#include "Constants.h"
#include "JSGame.h"
#include "D2Helpers.h"
#include "CriticalSections.h"
#include "D2Skills.h"
#include "MPQStats.h"
#include "Core.h"
#include "Helpers.h"
#include "Game.h"
#include "JSArea.h"
#include "JSGlobalClasses.h"
#include "JSParty.h"
#include "TimedAlloc.h"
#include "MapHeader.h"
#include "JSRoom.h"

#include <cassert>
#include <cmath>

JSAPI_FUNC(my_copyUnit) {
    JS_SET_RVAL(cx, vp, JSVAL_VOID);

    if (argc >= 1 && JSVAL_IS_OBJECT(JS_ARGV(cx, vp)[0]) && !JSVAL_IS_NULL(JS_ARGV(cx, vp)[0])) {
        JS_SET_RVAL(cx, vp, JSVAL_VOID);
        Private* myPrivate = (Private*)GetUnitPrivate(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[0]));

        if (!myPrivate)
            return JS_TRUE;

        if (myPrivate->dwPrivateType == PRIVATE_UNIT) {
            myUnit* lpOldUnit = (myUnit*)myPrivate;
            myUnit* lpUnit = new myUnit;

            if (lpUnit) {
                memcpy(lpUnit, lpOldUnit, sizeof(myUnit));
                JSObject* jsunit = BuildObject(cx, &unit_class, unit_methods, unit_props, lpUnit);
                if (!jsunit) {
                    delete lpUnit;
                    lpUnit = NULL;
                    THROW_ERROR(cx, "Couldn't copy unit");
                }
                JS_SET_RVAL(cx, vp, OBJECT_TO_JSVAL(jsunit));
            }
        } else if (myPrivate->dwPrivateType == PRIVATE_ITEM) {
            invUnit* lpOldUnit = (invUnit*)myPrivate;
            invUnit* lpUnit = new invUnit;

            if (lpUnit) {
                memcpy(lpUnit, lpOldUnit, sizeof(invUnit));
                JSObject* jsunit = BuildObject(cx, &unit_class, unit_methods, unit_props, lpUnit);
                if (!jsunit) {
                    delete lpUnit;
                    lpUnit = NULL;
                    THROW_ERROR(cx, "Couldn't copy unit");
                }
                JS_SET_RVAL(cx, vp, OBJECT_TO_JSVAL(jsunit));
            }
        }
    }

    return JS_TRUE;
}

JSAPI_FUNC(my_clickMap) {
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    uint16 nClickType = NULL, nShift = NULL, nX = NULL, nY = NULL;

    JS_SET_RVAL(cx, vp, JSVAL_FALSE);

    if (argc < 3)
        return JS_TRUE;
    JS_BeginRequest(cx);
    if (JSVAL_IS_INT(JS_ARGV(cx, vp)[0]))
        JS_ValueToUint16(cx, JS_ARGV(cx, vp)[0], &nClickType);
    if (JSVAL_IS_INT(JS_ARGV(cx, vp)[1]) || JSVAL_IS_BOOLEAN(JS_ARGV(cx, vp)[1]))
        JS_ValueToUint16(cx, JS_ARGV(cx, vp)[1], &nShift);
    if (JSVAL_IS_INT(JS_ARGV(cx, vp)[2]))
        JS_ValueToUint16(cx, JS_ARGV(cx, vp)[2], &nX);
    if (argc > 3 && JSVAL_IS_INT(JS_ARGV(cx, vp)[3]))
        JS_ValueToUint16(cx, JS_ARGV(cx, vp)[3], &nY);
    JS_EndRequest(cx);
    if (argc == 3 && JSVAL_IS_INT(JS_ARGV(cx, vp)[0]) && (JSVAL_IS_INT(JS_ARGV(cx, vp)[1]) || JSVAL_IS_BOOLEAN(JS_ARGV(cx, vp)[1])) &&
        JSVAL_IS_OBJECT(JS_ARGV(cx, vp)[2]) && !JSVAL_IS_NULL(JS_ARGV(cx, vp)[2])) {
        myUnit* mypUnit = GetUnitPrivate(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[2]));

        if (!mypUnit || (mypUnit->_dwPrivateType & PRIVATE_UNIT) != PRIVATE_UNIT)
            return JS_TRUE;

        // ClickMap waits for the game lock, as long as a frame in which the unit can be freed: find it under the lock.
        AutoCriticalRoom cRoom;
        if (!GameReady())
            return JS_TRUE;
        UnitAny* pUnit = D2CLIENT_FindUnit(mypUnit->dwUnitId, mypUnit->dwType);

        if (!pUnit)
            return JS_TRUE;

        Vars.dwSelectedUnitId = NULL;
        Vars.dwSelectedUnitType = NULL;
        JS_SET_RVAL(cx, vp, BOOLEAN_TO_JSVAL(ClickMap(nClickType, nX, nY, nShift, pUnit)));
    } else if (argc > 3 && JSVAL_IS_INT(JS_ARGV(cx, vp)[0]) && (JSVAL_IS_INT(JS_ARGV(cx, vp)[1]) || JSVAL_IS_BOOLEAN(JS_ARGV(cx, vp)[1])) &&
               JSVAL_IS_INT(JS_ARGV(cx, vp)[2]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[3])) {
        JS_SET_RVAL(cx, vp, BOOLEAN_TO_JSVAL(ClickMap(nClickType, nX, nY, nShift, NULL)));
    }

    return JS_TRUE;
}

JSAPI_FUNC(my_acceptTrade) {
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    // A mode argument is converted like any JS number so a query (1-3) is never mistaken for the accept toggle.
    int32 nMode = 0;
    if (argc > 0 && !JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[0], &nMode))
        return JS_FALSE;

    if (nMode == 1) // Called with a '1' it will return if we already accepted it or not
    {
        JS_SET_RVAL(cx, vp, BOOLEAN_TO_JSVAL((*p_D2CLIENT_bTradeAccepted)));
        return JS_TRUE;
    } else if (nMode == 2) // Called with a '2' it will return the trade flag
    {
        JS_SET_RVAL(cx, vp, INT_TO_JSVAL((*p_D2CLIENT_RecentTradeId)));
        return JS_TRUE;
    } else if (nMode == 3) // Called with a '3' it will return if the 'check' is red or not
    {
        JS_SET_RVAL(cx, vp, BOOLEAN_TO_JSVAL((*p_D2CLIENT_bTradeBlock)));
        return JS_TRUE;
    }

    AutoCriticalRoom* cRoom = new AutoCriticalRoom;

    if ((*p_D2CLIENT_RecentTradeId) == 3 || (*p_D2CLIENT_RecentTradeId) == 5 || (*p_D2CLIENT_RecentTradeId) == 7) {
        if ((*p_D2CLIENT_bTradeBlock)) {
            // Don't operate if we can't trade anyway ...
            JS_SET_RVAL(cx, vp, JSVAL_FALSE);
        } else if ((*p_D2CLIENT_bTradeAccepted)) {
            (*p_D2CLIENT_bTradeAccepted) = FALSE;
            D2CLIENT_CancelTrade();
            JS_SET_RVAL(cx, vp, JSVAL_TRUE);
        } else {
            (*p_D2CLIENT_bTradeAccepted) = TRUE;
            D2CLIENT_AcceptTrade();
            JS_SET_RVAL(cx, vp, JSVAL_TRUE);
        }
        delete cRoom;
        return JS_TRUE;
    }
    delete cRoom;
    THROW_ERROR(cx, "Invalid parameter passed to acceptTrade!");
}

JSAPI_FUNC(my_tradeOk) {
    JS_SET_RVAL(cx, vp, JSVAL_VOID);
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    AutoCriticalRoom* cRoom = new AutoCriticalRoom;
    TransactionDialogsInfo_t* pTdi = *p_D2CLIENT_pTransactionDialogsInfo;
    unsigned int i;

    if (pTdi != NULL) {
        for (i = 0; i < pTdi->numLines; ++i) {
            // Not sure if *p_D2CLIENT_TransactionDialogs == 1 necessary if it's in
            // the dialog list, but if it's not 1, a crash is guaranteed. (CrazyCasta)
            if (pTdi->dialogLines[i].handler == D2CLIENT_TradeOK && *p_D2CLIENT_TransactionDialogs == 1) {
                D2CLIENT_TradeOK();
                delete cRoom;
                return JS_TRUE;
            }
        }
    }
    delete cRoom;
    THROW_ERROR(cx, "Not in proper state to click ok to trade.");
}

JSAPI_FUNC(my_getDialogLines) {
    JS_SET_RVAL(cx, vp, JSVAL_VOID);

    TransactionDialogsInfo_t* pTdi = *p_D2CLIENT_pTransactionDialogsInfo;
    unsigned int i;
    JSObject* pReturnArray;
    JSObject* line;
    jsval js_text, js_selectable, js_line;
    JSFunction* jsf_handler;

    AutoCriticalRoom* cRoom = new AutoCriticalRoom;

    if (pTdi != NULL) {

        pReturnArray = JS_NewArrayObject(cx, 0, NULL);
        if (!pReturnArray || !JS_AddObjectRoot(cx, &pReturnArray)) {
            delete cRoom;
            return JS_FALSE;
        }
        for (i = 0; i < pTdi->numLines; ++i) {
            JSString* text = JS_NewUCStringCopyZ(cx, pTdi->dialogLines[i].text);
            if (!text) {
                JS_RemoveObjectRoot(cx, &pReturnArray);
                delete cRoom;
                return JS_FALSE;
            }
            js_text = STRING_TO_JSVAL(text);
            js_selectable = BOOLEAN_TO_JSVAL(pTdi->dialogLines[i].bMaybeSelectable);

            line = BuildObject(cx, &dialogLine_class, 0, 0, 0, 0);
            if (!line) {
                JS_RemoveObjectRoot(cx, &pReturnArray);
                delete cRoom;
                return JS_FALSE;
            }
            if (!JS_SetProperty(cx, line, "text", &js_text) || !JS_SetProperty(cx, line, "selectable", &js_selectable)) {
                JS_RemoveObjectRoot(cx, &pReturnArray);
                delete cRoom;
                return JS_FALSE;
            }

            jsf_handler = JS_DefineFunction(cx, line, "handler", my_clickDialog, 0, JSPROP_ENUMERATE);
            if (!jsf_handler) {
                JS_RemoveObjectRoot(cx, &pReturnArray);
                delete cRoom;
                return JS_FALSE;
            }
            // line -> JS_GetFunctionObject(jsf_handler) in 1.8.5

            // handler() or clickDialog() needs the private handler val stored somewhere
            JS_SetReservedSlot(line, 0, PRIVATE_TO_JSVAL(&pTdi->dialogLines[i]));
            // these privates dident work dident have private slots
            // JS_SetPrivate(cx, JS_GetFunctionObject(jsf_handler), &pTdi->dialogLines[i]);
            // JS_SetPrivate(cx, line,  &pTdi->dialogLines[i]);
            js_line = OBJECT_TO_JSVAL(line);
            if (!JS_SetElement(cx, pReturnArray, i, &js_line)) {
                JS_RemoveObjectRoot(cx, &pReturnArray);
                delete cRoom;
                return JS_FALSE;
            }
        }
        JS_SET_RVAL(cx, vp, OBJECT_TO_JSVAL(pReturnArray));
        JS_RemoveObjectRoot(cx, &pReturnArray);
    }
    delete cRoom;
    return JS_TRUE;
}
JSAPI_FUNC(my_clickDialog) {

    TransactionDialogsLine_t* tdl;

    tdl = (TransactionDialogsLine_t*)JSVAL_TO_PRIVATE(JS_GetReservedSlot(JSVAL_TO_OBJECT(JS_THIS(cx, vp)), 0));

    JS_SET_RVAL(cx, vp, JSVAL_VOID);
    bool clicked = false;
    {
        // A dialog line's handler is the game's own UI code, which only the game thread may run unlocked. The line must
        // be one of the open dialog's lines: one kept from an earlier getDialogLines() may point into a freed dialog.
        AutoCriticalRoom cRoom;
        TransactionDialogsInfo_t* pTdi = *p_D2CLIENT_pTransactionDialogsInfo;
        DWORD lines = pTdi ? min(pTdi->numLines, (DWORD)_countof(pTdi->dialogLines)) : 0;
        bool current = tdl != NULL && pTdi != NULL && tdl >= pTdi->dialogLines && tdl < pTdi->dialogLines + lines &&
                       ((BYTE*)tdl - (BYTE*)pTdi->dialogLines) % sizeof(TransactionDialogsLine_t) == 0;
        if (GameReady() && current && tdl->bMaybeSelectable) {
            tdl->handler();
            clicked = true;
        }
    }
    if (!clicked)
        THROW_ERROR(cx, "That dialog is not currently clickable.");

    JS_SET_RVAL(cx, vp, JSVAL_TRUE);
    return JS_TRUE;
}

JSAPI_FUNC(my_getPath) {
    GameWait wait;
    if (!wait.Ready())
        THROW_WARNING(cx, vp, "Game not ready");

    if (argc < 5)
        THROW_ERROR(cx, "Not enough parameters were passed to getPath!");

    uint lvl = 0, x = 0, y = 0, dx = 0, dy = 0, reductionType = 0, radius = 20;

    JS_BeginRequest(cx);
    if (!JS_ConvertArguments(cx, argc, JS_ARGV(cx, vp), "uuuuu/uu", &lvl, &x, &y, &dx, &dy, &reductionType, &radius)) {
        JS_EndRequest(cx);
        return JS_FALSE;
    }
    JS_EndRequest(cx);
    JSObject* thisObj = NULL;
    if (reductionType == 3) {
        jsval* argv = JS_ARGV(cx, vp);
        if (argc < 10 || !JSVAL_IS_FUNCTION(cx, argv[7]) || !JSVAL_IS_FUNCTION(cx, argv[8]) || !JSVAL_IS_FUNCTION(cx, argv[9]))
            THROW_ERROR(cx, "getPath reduction type 3 needs reject, reduce and mutate functions");
        // Computed before the game lock: boxing a primitive this allocates.
        jsval thisv = JS_THIS(cx, vp);
        if (JSVAL_IS_NULL(thisv))
            return JS_FALSE;
        thisObj = JSVAL_TO_OBJECT(thisv);
    }
    if (lvl == 0) {
        THROW_ERROR(cx, "Invalid level passed to getPath");
    }
    if (reductionType > 3)
        THROW_ERROR(cx, "Invalid path reducer value!");
    // Radius 1 already keeps every point of the path, so 0 adds nothing; the cap bounds the ring of jump targets the
    // reducer builds under the game lock.
    if (reductionType == 1 && (radius == 0 || radius > TeleportPathReducer::kMaxRadius))
        THROW_ERROR(cx, "Invalid radius passed to getPath");

    ScopedActMap map(lvl, wait);
    // A level outside the loaded act throws like getCollision: a bare JS_FALSE would end the script with no message.
    if (!map.ok())
        THROW_ERROR(cx, "Level Not loaded");

    Point start(x, y), end(dx, dy);

    PathReducer* reducer = NULL;
    switch (reductionType) {
    case 0:
        reducer = new WalkPathReducer(map.get(), DiagonalShortcut, radius);
        break;
    case 1:
        reducer = new TeleportPathReducer(map.get(), DiagonalShortcut, radius);
        break;
    case 2:
        reducer = new NoPathReducer(map.get());
        break;
    case 3:
        reducer = new JSPathReducer(map.get(), cx, thisObj, JS_ARGV(cx, vp)[7], JS_ARGV(cx, vp)[8], JS_ARGV(cx, vp)[9]);
        break;
    default:
        THROW_ERROR(cx, "Invalid path reducer value!");
        break;
    }

    PointList list;
#if defined(_TIME)
    AStarPath<TimedAlloc<Node, std::allocator<Node>>> path(map.get(), reducer);
#else
    AStarPath<> path(map.get(), reducer);
#endif

    // box18jsrefcount depth = JS_SuspendRequest(cx);

    path.GetPath(start, end, list, true);
    // The search's hold on the game lock ends before the points are built: BuildObject can run the GC, which the game
    // must not wait on.
    map->CleanUp();
    // A failed type-3 callback left its exception, stop or out-of-memory report pending.
    if (reducer->Failed()) {
        delete reducer;
        return JS_FALSE;
    }
    // box18JS_ResumeRequest(cx, depth);
#if defined(_TIME)
    char p[510];
    sprintf_s(p, 510, "%s\\stats.txt", Vars.szPath);
    FILE* f;
    fopen_s(&f, p, "a+");
    path.GetAllocator().DumpStats(f);
    fclose(f);
#endif

    int count = list.size();

    // The points stay rooted until the array holds them: building a later point can run the GC.
    JS::AutoValueVector vec(cx);
    if (!vec.resize(count)) {
        delete reducer;
        return JS_FALSE;
    }
    for (int i = 0; i < count; i++) {
        jsval jx = INT_TO_JSVAL(list[i].first), jy = INT_TO_JSVAL(list[i].second);

        JSObject* point = BuildObject(cx);
        if (!point) {
            delete reducer;
            return JS_FALSE;
        }
        vec[i] = OBJECT_TO_JSVAL(point);
        if (!JS_SetProperty(cx, point, "x", &jx) || !JS_SetProperty(cx, point, "y", &jy)) {
            delete reducer;
            return JS_FALSE;
        }
    }

    JSObject* arr = JS_NewArrayObject(cx, count, vec.begin());
    if (!arr) {
        delete reducer;
        return JS_FALSE;
    }
    JS_SET_RVAL(cx, vp, OBJECT_TO_JSVAL(arr));

    delete reducer;
    return JS_TRUE;
}

JSAPI_FUNC(my_getCollision) {
    GameWait wait;
    if (!wait.Ready()) {
        THROW_WARNING(cx, vp, "Game not ready");
    }

    uint32 nLevelId, nX, nY;
    JS_BeginRequest(cx);
    if (!JS_ConvertArguments(cx, argc, JS_ARGV(cx, vp), "uuu", &nLevelId, &nX, &nY)) {
        JS_EndRequest(cx);
        return JS_FALSE;
    }
    JS_EndRequest(cx);

    Point point(nX, nY);
    ScopedActMap map(nLevelId, wait);
    if (!map.ok())
        THROW_ERROR(cx, "Level Not loaded");
    // if(!map->IsValidPoint(point))  //return avoid instead and make it not lvl depenant
    //	{ map->CleanUp(); THROW_ERROR(cx, "Invalid point!");}

    jsval rval;
    JS_BeginRequest(cx);
    rval = JS_NumberValue(map->GetMapData(point, true));
    JS_EndRequest(cx);
    JS_SET_RVAL(cx, vp, rval);

    return JS_TRUE;
}

JSAPI_FUNC(my_clickItem) {
    typedef void __fastcall clickequip(UnitAny * pPlayer, Inventory * pIventory, int loc);

    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");
    JS_SET_RVAL(cx, vp, JSVAL_NULL);

    AutoCriticalRoom* cRoom = new AutoCriticalRoom;

    if (*p_D2CLIENT_TransactionDialog != 0 || *p_D2CLIENT_TransactionDialogs != 0 || *p_D2CLIENT_TransactionDialogs_2 != 0) {
        delete cRoom;
        JS_SET_RVAL(cx, vp, JSVAL_FALSE);
        return JS_TRUE;
    }

    // Read under the lock: the player can leave between WaitForGameReady and here.
    UnitAny* pPlayer = D2CLIENT_GetPlayerUnit();
    if (!pPlayer || !pPlayer->pInventory) {
        delete cRoom;
        JS_SET_RVAL(cx, vp, JSVAL_FALSE);
        return JS_TRUE;
    }

    myUnit* pmyUnit = NULL;
    UnitAny* pUnit = NULL;

    // int ScreenSize = D2GFX_GetScreenSize();

    POINT Belt[] = {
        {0, 0}, // 0
        {1, 0}, // 1
        {2, 0}, // 2
        {3, 0}, // 3

        {0, 1}, // 4
        {1, 1}, // 5
        {2, 1}, // 6
        {3, 1}, // 7

        {0, 2}, // 8
        {1, 2}, // 9
        {2, 2}, // 10
        {3, 2}, // 11

        {0, 3}, // 12
        {1, 3}, // 13
        {2, 3}, // 14
        {3, 3}, // 15
    };

    *p_D2CLIENT_CursorHoverX = 0xFFFFFFFF;
    *p_D2CLIENT_CursorHoverY = 0xFFFFFFFF;

    if (argc == 1 && JSVAL_IS_OBJECT(JS_ARGV(cx, vp)[0])) {
        pmyUnit = GetUnitPrivate(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[0]));

        if (!pmyUnit || (pmyUnit->_dwPrivateType & PRIVATE_UNIT) != PRIVATE_UNIT) {
            delete cRoom;
            return JS_TRUE;
        }

        pUnit = D2CLIENT_FindUnit(pmyUnit->dwUnitId, pmyUnit->dwType);

        if (!pUnit) {
            delete cRoom;
            return JS_TRUE;
        }

        clickequip* click = (clickequip*)*(DWORD*)(D2CLIENT_BodyClickTable + (4 * pUnit->pItemData->BodyLocation));

        if (!click) {
            delete cRoom;
            return JS_TRUE;
        }

        click(pPlayer, pPlayer->pInventory, pUnit->pItemData->BodyLocation);
        delete cRoom;
        return JS_TRUE;
    } else if (argc == 2 && JSVAL_IS_INT(JS_ARGV(cx, vp)[0]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[1])) {
        jsint nClickType = JSVAL_TO_INT(JS_ARGV(cx, vp)[0]);
        jsint nBodyLoc = JSVAL_TO_INT(JS_ARGV(cx, vp)[1]);

        if (nClickType == NULL) {
            clickequip* click = (clickequip*)*(DWORD*)(D2CLIENT_BodyClickTable + (4 * nBodyLoc));

            if (!click) {
                delete cRoom;
                return JS_TRUE;
            }

            click(pPlayer, pPlayer->pInventory, nBodyLoc);

        }
        // Click Merc Gear
        else if (nClickType == 4) {
            if (nBodyLoc == 1 || nBodyLoc == 3 || nBodyLoc == 4) {
                UnitAny* pMerc = GetMercUnit(pPlayer);

                if (pMerc) {
                    D2CLIENT_MercItemAction(0x61, nBodyLoc);
                    JS_SET_RVAL(cx, vp, JSVAL_TRUE);
                }
            }
        }
        delete cRoom;
        return JS_TRUE;
    } else if (argc == 2 && JSVAL_IS_INT(JS_ARGV(cx, vp)[0]) && JSVAL_IS_OBJECT(JS_ARGV(cx, vp)[1])) {
        pmyUnit = GetUnitPrivate(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[1]));

        if (!pmyUnit || (pmyUnit->_dwPrivateType & PRIVATE_UNIT) != PRIVATE_UNIT) {
            delete cRoom;
            return JS_TRUE;
        }

        pUnit = D2CLIENT_FindUnit(pmyUnit->dwUnitId, pmyUnit->dwType);

        jsint nClickType = JSVAL_TO_INT(JS_ARGV(cx, vp)[0]);

        if (!pUnit || !(pUnit->dwType == UNIT_ITEM) || !pUnit->pItemData) {
            delete cRoom;
            THROW_ERROR(cx, "Object is not an item!");
        }

        int InventoryLocation = GetItemLocation(pUnit);
        int ClickLocation = LOCATION_NULL;

        int x = pUnit->pItemPath->dwPosX;
        int y = pUnit->pItemPath->dwPosY;

        *p_D2CLIENT_CursorHoverX = x;
        *p_D2CLIENT_CursorHoverY = y;

        InventoryLayout* pLayout = NULL;

        if (nClickType == 4) {
            UnitAny* pMerc = GetMercUnit(pPlayer);

            if (pMerc)
                if (pUnit->pItemData && pUnit->pItemData->pOwner)
                    if (pUnit->pItemData->pOwner->dwUnitId == pMerc->dwUnitId) {
                        JS_SET_RVAL(cx, vp, JSVAL_TRUE);
                        D2CLIENT_MercItemAction(0x61, pUnit->pItemData->BodyLocation);
                    }
            delete cRoom;
            return JS_TRUE;
        } else if (InventoryLocation == LOCATION_INVENTORY || InventoryLocation == LOCATION_STASH || InventoryLocation == LOCATION_CUBE) {
            switch (InventoryLocation) {
            case LOCATION_INVENTORY:
                pLayout = (InventoryLayout*)p_D2CLIENT_InventoryLayout;
                ClickLocation = CLICKTARGET_INVENTORY;
                break;
            case LOCATION_STASH:
                pLayout = (InventoryLayout*)p_D2CLIENT_StashLayout;
                ClickLocation = CLICKTARGET_STASH;
                break;
            case LOCATION_CUBE:
                pLayout = (InventoryLayout*)p_D2CLIENT_CubeLayout;
                ClickLocation = CLICKTARGET_CUBE;
                break;
            }

            x = pLayout->Left + x * pLayout->SlotPixelWidth + 10;
            y = pLayout->Top + y * pLayout->SlotPixelHeight + 10;

            if (nClickType == NULL)
                D2CLIENT_LeftClickItem(ClickLocation, pPlayer, pPlayer->pInventory, x, y, nClickType, pLayout);
            // D2CLIENT_LeftClickItem(D2CLIENT_GetPlayerUnit(), D2CLIENT_GetPlayerUnit()->pInventory, x, y, nClickType, pLayout,
            // pUnit->pItemData->ItemLocation);
            else
                D2CLIENT_RightClickItem(x, y, ClickLocation, pPlayer, pPlayer->pInventory);
            // D2CLIENT_RightClickItem(x,y, pUnit->pItemData->ItemLocation, D2CLIENT_GetPlayerUnit(), D2CLIENT_GetPlayerUnit()->pInventory);

        } else if (InventoryLocation == LOCATION_BELT) {
            int i = x;

            if (i < 0 || i > 0x0F) {
                delete cRoom;
                return JS_TRUE;
            }

            if (D2GFX_GetScreenSize() == 2) {
                x = 440 + (Belt[i].x * 29);
                y = 580 - (Belt[i].y * 29);
            } else {
                x = 360 + (Belt[i].x * 29);
                y = 460 - (Belt[i].y * 29);
            }
            if (nClickType == NULL)
                D2CLIENT_ClickBelt(x, y, pPlayer->pInventory);
            else
                D2CLIENT_ClickBeltRight(pPlayer->pInventory, pPlayer, nClickType == 1 ? FALSE : TRUE, i);
        } else if (D2CLIENT_GetCursorItem() == pUnit) {
            if (nClickType < 1 || nClickType > 12) {
                delete cRoom;
                return JS_TRUE;
            }

            clickequip* click = (clickequip*)*(DWORD*)(D2CLIENT_BodyClickTable + (4 * nClickType));

            if (!click) {
                delete cRoom;
                return JS_TRUE;
            }

            click(pPlayer, pPlayer->pInventory, nClickType);
        }
    } else if (argc == 4) {
        if (JSVAL_IS_INT(JS_ARGV(cx, vp)[0]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[1]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[2]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[3])) {
            jsint nButton = JSVAL_TO_INT(JS_ARGV(cx, vp)[0]);
            jsint nX = JSVAL_TO_INT(JS_ARGV(cx, vp)[1]);
            jsint nY = JSVAL_TO_INT(JS_ARGV(cx, vp)[2]);
            jsint nLoc = JSVAL_TO_INT(JS_ARGV(cx, vp)[3]);

            int clickTarget = LOCATION_NULL;
            InventoryLayout* pLayout = NULL;

            *p_D2CLIENT_CursorHoverX = nX;
            *p_D2CLIENT_CursorHoverY = nY;

            // Fixing the x/y click spot for items taking more than one inventory square- so Diablo can handle it!
            if (nLoc != LOCATION_BELT) {
                UnitAny* pItem = D2CLIENT_GetCursorItem();
                if (pItem) {
                    ItemTxt* pTxt = D2COMMON_GetItemText(pItem->dwTxtFileNo);
                    if (pTxt) {
                        if (pTxt->ySize > 1)
                            nY += 1;

                        if (pTxt->xSize > 1)
                            nX += 1;
                    }
                }
            }
            // nLoc is click target locations=: LOCATION_INVENTORY=inventory, LOCATION_TRADE=player trade, LOCATION_CUBE=cube, LOCATION_STASH=stash,
            // LOCATION_BELT=belt
            if (nLoc == LOCATION_INVENTORY || nLoc == LOCATION_TRADE || nLoc == LOCATION_CUBE || nLoc == LOCATION_STASH) {
                switch (nLoc) {
                case LOCATION_INVENTORY:
                    pLayout = (InventoryLayout*)p_D2CLIENT_InventoryLayout;
                    clickTarget = CLICKTARGET_INVENTORY;
                    break;
                case LOCATION_TRADE:
                    pLayout = (InventoryLayout*)p_D2CLIENT_TradeLayout;
                    clickTarget = CLICKTARGET_TRADE;
                    break;
                case LOCATION_CUBE:
                    pLayout = (InventoryLayout*)p_D2CLIENT_CubeLayout;
                    clickTarget = CLICKTARGET_CUBE;
                    break;
                case LOCATION_STASH:
                    pLayout = (InventoryLayout*)p_D2CLIENT_StashLayout;
                    clickTarget = CLICKTARGET_STASH;
                    break;
                }

                int x = pLayout->Left + nX * pLayout->SlotPixelWidth + 10;
                int y = pLayout->Top + nY * pLayout->SlotPixelHeight + 10;

                if (nButton == 0) // Left Click
                    D2CLIENT_LeftClickItem(clickTarget, pPlayer, pPlayer->pInventory, x, y, 1, pLayout);
                else if (nButton == 1) // Right Click
                    D2CLIENT_RightClickItem(x, y, clickTarget, pPlayer, pPlayer->pInventory);
                else if (nButton == 2) // Shift Left Click
                    D2CLIENT_LeftClickItem(clickTarget, pPlayer, pPlayer->pInventory, x, y, 5, pLayout);

                delete cRoom;
                JS_SET_RVAL(cx, vp, JSVAL_TRUE);
                return JS_TRUE;
            } else if (nLoc == LOCATION_BELT) // Belt
            {

                int z = -1;

                for (UINT i = 0; i < ArraySize(Belt); i++) {
                    if (Belt[i].x == nX && Belt[i].y == nY) {
                        z = (int)i;
                        break;
                    }
                }

                if (z == -1) {
                    delete cRoom;
                    return JS_TRUE;
                }

                int x = NULL;
                int y = NULL;

                if (D2GFX_GetScreenSize() == 2) {
                    x = 440 + (Belt[z].x * 29);
                    y = 580 - (Belt[z].y * 29);
                } else {
                    x = 360 + (Belt[z].x * 29);
                    y = 460 - (Belt[z].y * 29);
                }

                if (nButton == 0)
                    D2CLIENT_ClickBelt(x, y, pPlayer->pInventory);
                else if (nButton == 1)
                    D2CLIENT_ClickBeltRight(pPlayer, pPlayer->pInventory, FALSE, z);
                else if (nButton == 2)
                    D2CLIENT_ClickBeltRight(pPlayer, pPlayer->pInventory, TRUE, z);

                delete cRoom;
                JS_SET_RVAL(cx, vp, JSVAL_TRUE);
                return JS_TRUE;
            }
        }
    }
    JS_SET_RVAL(cx, vp, JSVAL_TRUE);
    delete cRoom;
    return JS_TRUE;
}

JSAPI_FUNC(my_getLocaleString) {
    JS_SET_RVAL(cx, vp, JSVAL_VOID);
    if (argc < 1 || !JSVAL_IS_INT(JS_ARGV(cx, vp)[0]))
        return JS_TRUE;

    uint16 localeId;
    JS_BeginRequest(cx);
    JS_ValueToUint16(cx, JS_ARGV(cx, vp)[0], &localeId);
    wchar_t* wString = D2LANG_GetLocaleText(localeId);
    bool stored = StoreString(vp, JS_NewUCStringCopyZ(cx, wString));
    JS_EndRequest(cx);
    if (!stored)
        return JS_FALSE;

    return JS_TRUE;
}

JSAPI_FUNC(my_rand) {
    if (argc < 2 || !JSVAL_IS_INT(JS_ARGV(cx, vp)[0]) || !JSVAL_IS_INT(JS_ARGV(cx, vp)[1])) {
        JS_SET_RVAL(cx, vp, INT_TO_JSVAL(0));
        return JS_TRUE;
    }

    jsint high;
    jsint low;
    JS_BeginRequest(cx);
    if (JS_ConvertArguments(cx, 2, JS_ARGV(cx, vp), "ii", &low, &high) == JS_FALSE) {
        JS_EndRequest(cx);
        THROW_ERROR(cx, "Could not convert Rand aruments");
    }
    JS_EndRequest(cx);

    // The width in 64 bits: the whole int range holds 2^32 values.
    long long width = (long long)high - low + 1;
    if (width <= 1) {
        JS_SET_RVAL(cx, vp, INT_TO_JSVAL(high));
        return JS_TRUE;
    }

    // Never the game's seed: D2GAME_Rand advances the player's seed, which only the game thread may write. Two words
    // keep each value's chance within one part in 2^32 of the others; one favours the low part of a range between 2^31
    // and 2^32 values wide, up to 2:1.
    unsigned int words[2] = {0, 0};
    unsigned long long draw;
    if (rand_s(&words[0]) == 0 && rand_s(&words[1]) == 0)
        draw = ((unsigned long long)words[0] << 32) | words[1];
    else
        draw = GetTickCount(); // rand_s returns an error only when RtlGenRandom does; the tick count keeps the native working.
    JS_SET_RVAL(cx, vp, INT_TO_JSVAL((jsint)(low + (long long)(draw % (unsigned long long)width))));
    return JS_TRUE;
}

enum DistancePoint { DISTANCE_POINT_OK, DISTANCE_POINT_GONE, DISTANCE_POINT_FAILED };

// A Unit gives its live position; any other object gives its x/y properties, as the 1-argument and two-object
// forms do. GONE = a Unit that has left the game (the caller's no-unit return); FAILED = reading or converting x/y
// threw.
static DistancePoint GetDistancePoint(JSContext* cx, JSObject* obj, jsint* x, jsint* y) {
    myUnit* pmyUnit = GetUnitPrivate(cx, obj);
    if (pmyUnit) {
        if ((pmyUnit->_dwPrivateType & PRIVATE_UNIT) != PRIVATE_UNIT)
            return DISTANCE_POINT_GONE;
        UnitAny* pUnit = D2CLIENT_FindUnit(pmyUnit->dwUnitId, pmyUnit->dwType);
        if (!pUnit)
            return DISTANCE_POINT_GONE;
        *x = D2CLIENT_GetUnitX(pUnit);
        *y = D2CLIENT_GetUnitY(pUnit);
        return DISTANCE_POINT_OK;
    }
    jsval vx, vy;
    if (!JS_GetProperty(cx, obj, "x", &vx) || !JS_GetProperty(cx, obj, "y", &vy))
        return DISTANCE_POINT_FAILED;
    JS_BeginRequest(cx);
    if (!JS_ValueToECMAInt32(cx, vx, x) || !JS_ValueToECMAInt32(cx, vy, y)) {
        JS_EndRequest(cx);
        return DISTANCE_POINT_FAILED;
    }
    JS_EndRequest(cx);
    return DISTANCE_POINT_OK;
}

JSAPI_FUNC(my_getDistance) {
    JS_SET_RVAL(cx, vp, JSVAL_VOID);
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    // TODO: Add the type of distance to the api design
    jsint nX1 = NULL;
    jsint nX2 = NULL;
    jsint nY1 = NULL;
    jsint nY2 = NULL;

    if (argc == 1 && JSVAL_IS_OBJECT(JS_ARGV(cx, vp)[0])) {
        jsval x1, y1;
        if (JS_GetProperty(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[0]), "x", &x1) && JS_GetProperty(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[0]), "y", &y1)) {
            nX1 = D2CLIENT_GetUnitX(D2CLIENT_GetPlayerUnit());
            nY1 = D2CLIENT_GetUnitY(D2CLIENT_GetPlayerUnit());
            JS_BeginRequest(cx);
            JS_ValueToECMAInt32(cx, x1, &nX2);
            JS_ValueToECMAInt32(cx, y1, &nY2);
            JS_EndRequest(cx);
        }
    } else if (argc == 2) {
        if (JSVAL_IS_INT(JS_ARGV(cx, vp)[0]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[1])) {
            nX1 = D2CLIENT_GetUnitX(D2CLIENT_GetPlayerUnit());
            nY1 = D2CLIENT_GetUnitY(D2CLIENT_GetPlayerUnit());
            JS_BeginRequest(cx);
            JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[0], &nX2);
            JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[1], &nY2);
            JS_EndRequest(cx);
        } else if (JSVAL_IS_OBJECT(JS_ARGV(cx, vp)[0]) && JSVAL_IS_OBJECT(JS_ARGV(cx, vp)[1])) {
            jsval x, y, x2, y2;
            if (JS_GetProperty(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[0]), "x", &x) && JS_GetProperty(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[0]), "y", &y) &&
                JS_GetProperty(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[1]), "x", &x2) && JS_GetProperty(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[1]), "y", &y2)) {
                JS_BeginRequest(cx);
                JS_ValueToECMAInt32(cx, x, &nX1);
                JS_ValueToECMAInt32(cx, y, &nY1);
                JS_ValueToECMAInt32(cx, x2, &nX2);
                JS_ValueToECMAInt32(cx, y2, &nY2);
                JS_EndRequest(cx);
            }
        }
    } else if (argc == 3) {
        if (JSVAL_IS_OBJECT(JS_ARGV(cx, vp)[0]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[1]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[2])) {
            DistancePoint point = GetDistancePoint(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[0]), &nX1, &nY1);
            if (point == DISTANCE_POINT_FAILED)
                return JS_FALSE;
            if (point == DISTANCE_POINT_GONE)
                return JS_TRUE;
            JS_BeginRequest(cx);
            JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[1], &nX2);
            JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[2], &nY2);
            JS_EndRequest(cx);
        } else if (JSVAL_IS_INT(JS_ARGV(cx, vp)[0]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[1]) && JSVAL_IS_OBJECT(JS_ARGV(cx, vp)[2])) {
            DistancePoint point = GetDistancePoint(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[2]), &nX1, &nY1);
            if (point == DISTANCE_POINT_FAILED)
                return JS_FALSE;
            if (point == DISTANCE_POINT_GONE)
                return JS_TRUE;
            JS_BeginRequest(cx);
            JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[0], &nX2);
            JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[1], &nY2);
            JS_EndRequest(cx);
        }
    } else if (argc == 4) {
        if (JSVAL_IS_INT(JS_ARGV(cx, vp)[0]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[1]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[2]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[3])) {
            JS_BeginRequest(cx);
            JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[0], &nX1);
            JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[1], &nY1);
            JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[2], &nX2);
            JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[3], &nY2);
            JS_EndRequest(cx);
        }
    }
    jsdouble jsdist = (jsdouble)abs(GetDistance(nX1, nY1, nX2, nY2));
    jsval rval;
    JS_BeginRequest(cx);
    rval = JS_NumberValue(jsdist);
    JS_EndRequest(cx);
    JS_SET_RVAL(cx, vp, rval);
    return JS_TRUE;
}

JSAPI_FUNC(my_gold) {
    // Every early JS_TRUE return must leave a value: an unset rval hands the script this function (truthy).
    JS_SET_RVAL(cx, vp, JSVAL_VOID);
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    jsint nGold = NULL;
    jsint nMode = 1;

    if (argc > 0 && JSVAL_IS_INT(JS_ARGV(cx, vp)[0]))
        nGold = JSVAL_TO_INT(JS_ARGV(cx, vp)[0]);

    if (argc > 1 && JSVAL_IS_INT(JS_ARGV(cx, vp)[1]))
        nMode = JSVAL_TO_INT(JS_ARGV(cx, vp)[1]);

    SendGold(nGold, nMode);
    return JS_TRUE;
}

JSAPI_FUNC(my_checkCollision) {
    JS_SET_RVAL(cx, vp, JSVAL_VOID);
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    if (argc == 3 && JSVAL_IS_OBJECT(JS_ARGV(cx, vp)[0]) && JSVAL_IS_OBJECT(JS_ARGV(cx, vp)[1]) && JSVAL_IS_INT(JS_ARGV(cx, vp)[2])) {
        myUnit* pUnitA = GetUnitPrivate(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[0]));
        myUnit* pUnitB = GetUnitPrivate(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[1]));
        jsint nBitMask = JSVAL_TO_INT(JS_ARGV(cx, vp)[2]);

        if (!pUnitA || (pUnitA->_dwPrivateType & PRIVATE_UNIT) != PRIVATE_UNIT || !pUnitB || (pUnitB->_dwPrivateType & PRIVATE_UNIT) != PRIVATE_UNIT)
            return JS_TRUE;

        UnitAny* pUnit1 = D2CLIENT_FindUnit(pUnitA->dwUnitId, pUnitA->dwType);
        UnitAny* pUnit2 = D2CLIENT_FindUnit(pUnitB->dwUnitId, pUnitB->dwType);

        // A unit that left the game reads as blocked on every requested layer, so callers skip it.
        if (!pUnit1 || !pUnit2) {
            JS_SET_RVAL(cx, vp, INT_TO_JSVAL(nBitMask));
            return JS_TRUE;
        }

        JS_SET_RVAL(cx, vp, INT_TO_JSVAL(D2COMMON_CheckUnitCollision(pUnit1, pUnit2, (WORD)nBitMask)));
        return JS_TRUE;
    }

    return JS_TRUE;
}

JSAPI_FUNC(my_getCursorType) {
    jsint nType = NULL;

    if (argc > 0 && !JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[0], &nType))
        return JS_FALSE;

    JS_SET_RVAL(cx, vp, INT_TO_JSVAL(nType == 1 ? *p_D2CLIENT_ShopCursorType : *p_D2CLIENT_RegularCursorType));

    return JS_TRUE;
}

JSAPI_FUNC(my_getSkillByName) {
    JS_SET_RVAL(cx, vp, JSVAL_VOID);
    if (argc < 1 || !JSVAL_IS_STRING(JS_ARGV(cx, vp)[0]))
        return JS_TRUE;

    // NULL is an out-of-memory failure the engine has already reported.
    char* lpszText = JS_EncodeStringToUTF8(cx, JSVAL_TO_STRING(JS_ARGV(cx, vp)[0]));
    if (!lpszText)
        return JS_FALSE;

    for (int i = 0; i < ArraySize(Game_Skills); i++) {
        if (!_strcmpi(Game_Skills[i].name, lpszText)) {
            JS_SET_RVAL(cx, vp, INT_TO_JSVAL(Game_Skills[i].skillID));
            break;
        }
    }

    JS_free(cx, lpszText);
    return JS_TRUE;
}

JSAPI_FUNC(my_getSkillById) {
    JS_SET_RVAL(cx, vp, JSVAL_VOID);
    if (argc < 1 || !JSVAL_IS_INT(JS_ARGV(cx, vp)[0]))
        return JS_TRUE;

    jsint nId = JSVAL_TO_INT(JS_ARGV(cx, vp)[0]);
    JS_BeginRequest(cx);
    bool stored = StoreString(vp, JS_NewStringCopyZ(cx, "Unknown"));
    JS_EndRequest(cx);
    if (!stored)
        return JS_FALSE;
    int row = 0;
    if (FillBaseStat("skills", nId, "skilldesc", &row, sizeof(int))) {
        if (FillBaseStat("skilldesc", row, "str name", &row, sizeof(int))) {
            wchar_t* szName = D2LANG_GetLocaleText((WORD)row);
            if (!StoreString(vp, JS_NewUCStringCopyZ(cx, szName)))
                return JS_FALSE;
        }
    }

    return JS_TRUE;
}

JSAPI_FUNC(my_getTextSize) {
    if (argc < 2 || !JSVAL_IS_STRING(JS_ARGV(cx, vp)[0]) || !JSVAL_IS_INT(JS_ARGV(cx, vp)[1])) {
        JS_SET_RVAL(cx, vp, JSVAL_FALSE);
        return JS_TRUE;
    }

    const wchar_t* pString = JS_GetStringCharsZ(cx, JS_ValueToString(cx, JS_ARGV(cx, vp)[0]));
    if (!pString)
        THROW_ERROR(cx, "Could not convert string");

    POINT r = CalculateTextLen(pString, JSVAL_TO_INT(JS_ARGV(cx, vp)[1]));
    jsval x = INT_TO_JSVAL(r.x);
    jsval y = INT_TO_JSVAL(r.y);

    JSObject* pObj = NULL;
    if (argc > 2 && JSVAL_IS_BOOLEAN(JS_ARGV(cx, vp)[2]) && JSVAL_TO_BOOLEAN(JS_ARGV(cx, vp)[2]) == TRUE) {
        // return an object with a height/width rather than an array
        pObj = BuildObject(cx, NULL);
        if (!pObj)
            THROW_ERROR(cx, "Could not build object");
        if (!JS_AddRoot(cx, &pObj))
            return JS_FALSE;
        if (!JS_SetProperty(cx, pObj, "width", &x) || !JS_SetProperty(cx, pObj, "height", &y)) {
            JS_RemoveRoot(cx, &pObj);
            return JS_FALSE;
        }
    } else {
        JS_BeginRequest(cx);
        pObj = JS_NewArrayObject(cx, 0, NULL);
        if (!pObj || !JS_AddRoot(cx, &pObj)) {
            JS_EndRequest(cx);
            return JS_FALSE;
        }
        if (!JS_SetElement(cx, pObj, 0, &x) || !JS_SetElement(cx, pObj, 1, &y)) {
            JS_RemoveRoot(cx, &pObj);
            JS_EndRequest(cx);
            return JS_FALSE;
        }
        JS_EndRequest(cx);
    }
    JS_SET_RVAL(cx, vp, OBJECT_TO_JSVAL(pObj));
    JS_RemoveRoot(cx, &pObj);
    return JS_TRUE;
}

JSAPI_FUNC(my_getTradeInfo) {
    // set default return value to false
    JS_SET_RVAL(cx, vp, JSVAL_FALSE);

    if (argc < 1)
        return JS_TRUE;

    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    if (!JSVAL_IS_INT(JS_ARGV(cx, vp)[0]))
        return JS_TRUE;

    jsint nMode = JSVAL_TO_INT(JS_ARGV(cx, vp)[0]);

    switch (nMode) {
    case 0:
        JS_SET_RVAL(cx, vp, INT_TO_JSVAL((*p_D2CLIENT_RecentTradeId)));
        break;
    case 1: {
        // FIXME
        // char* tmp = UnicodeToAnsi((wchar_t*)(*p_D2CLIENT_RecentTradeName));
        //*rval = STRING_TO_JSVAL(JS_NewStringCopyZ(cx, tmp));
        // delete[] tmp;
        // Temporary return value to keep it kosher
        JS_SET_RVAL(cx, vp, JSVAL_NULL);
    } break;
    case 2:
        JS_SET_RVAL(cx, vp, INT_TO_JSVAL((*p_D2CLIENT_RecentTradeId)));
        break;
    default:
        JS_SET_RVAL(cx, vp, JSVAL_FALSE);
        break;
    }
    return JS_TRUE;
}

JSAPI_FUNC(my_getUIFlag) {
    if (argc < 1 || !JSVAL_IS_INT(JS_ARGV(cx, vp)[0])) {
        JS_SET_RVAL(cx, vp, JSVAL_VOID);
        return JS_TRUE;
    }

    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    jsint nUIId = JSVAL_TO_INT(JS_ARGV(cx, vp)[0]);
    JS_SET_RVAL(cx, vp, BOOLEAN_TO_JSVAL(D2CLIENT_GetUIState(nUIId)));

    return JS_TRUE;
}

JSAPI_FUNC(my_getWaypoint) {
    if (argc < 1 || !JSVAL_IS_INT(JS_ARGV(cx, vp)[0])) {
        JS_SET_RVAL(cx, vp, JSVAL_FALSE);
        return JS_TRUE;
    }

    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    jsint nWaypointId = JSVAL_TO_INT(JS_ARGV(cx, vp)[0]);

    if (nWaypointId > 40)
        nWaypointId = NULL;

    JS_SET_RVAL(cx, vp, BOOLEAN_TO_JSVAL(!!D2COMMON_CheckWaypoint((*p_D2CLIENT_WaypointTable), nWaypointId)));

    return JS_TRUE;
}

JSAPI_FUNC(my_quitGame) {
    JS_SET_RVAL(cx, vp, JSVAL_FALSE);
    if (ClientState() != ClientStateMenu)
        D2CLIENT_ExitGame();

    // give the core a chance to shut down
    Shutdown();
    TerminateProcess(GetCurrentProcess(), 0);

    return JS_TRUE;
}

JSAPI_FUNC(my_quit) {
    JS_SET_RVAL(cx, vp, JSVAL_FALSE);
    Vars.bQuitting = true;
    if (ClientState() != ClientStateMenu)
        D2CLIENT_ExitGame();

    return JS_TRUE;
}

JSAPI_FUNC(my_playSound) {
    // I need to take a closer look at the D2CLIENT_PlaySound function
    if (argc < 1 || !JSVAL_IS_INT(JS_ARGV(cx, vp)[0])) {
        JS_SET_RVAL(cx, vp, JSVAL_FALSE);
        return JS_TRUE;
    }

    jsint nSoundId = JSVAL_TO_INT(JS_ARGV(cx, vp)[0]);
    // D2CLIENT_PlaySound(nSoundId);

    JS_SET_RVAL(cx, vp, JSVAL_TRUE);
    return JS_TRUE;
}

JSAPI_FUNC(my_say) {
    JS_SET_RVAL(cx, vp, JSVAL_FALSE);

    for (uint i = 0; i < argc; i++) {
        if (!JSVAL_IS_NULL(JS_ARGV(cx, vp)[i])) {
            JS_BeginRequest(cx);
            if (!JS_ConvertValue(cx, JS_ARGV(cx, vp)[i], JSTYPE_STRING, &(JS_ARGV(cx, vp)[i]))) {
                JS_EndRequest(cx);
                JS_ReportError(cx, "Converting to string failed");
                return JS_FALSE;
            }

            const wchar_t* Text = JS_GetStringCharsZ(cx, JS_ValueToString(cx, JS_ARGV(cx, vp)[i]));
            if (Text == NULL) {
                JS_EndRequest(cx);
                JS_ReportError(cx, "Could not get string for value");
                return JS_FALSE;
            }
            JS_EndRequest(cx);
            // box18jsrefcount depth = JS_SuspendRequest(cx);
            if (Text)
                Say(L"%s", Text);
            // box18JS_ResumeRequest(cx, depth);
        }
    }

    JS_SET_RVAL(cx, vp, JSVAL_TRUE);
    return JS_TRUE;
}

JSAPI_FUNC(my_clickParty) {
    JS_SET_RVAL(cx, vp, JSVAL_FALSE);

    if (argc < 2 || JSVAL_IS_PRIMITIVE(JS_ARGV(cx, vp)[0]) || !JSVAL_IS_INT(JS_ARGV(cx, vp)[1]))
        return JS_TRUE;

    myParty* pParty = (myParty*)JS_GetInstancePrivate(cx, JSVAL_TO_OBJECT(JS_ARGV(cx, vp)[0]), &party_class, NULL);
    if (!pParty)
        return JS_TRUE;

    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    jsint nMode = JSVAL_TO_INT(JS_ARGV(cx, vp)[1]);

    if (nMode < 0 || nMode > 5)
        return JS_TRUE;

    BnetData* pData = (*p_D2LAUNCH_BnData);

    // Attempt to loot player, check first if it's hardcore
    if (nMode == 0 && pData && !(pData->nCharFlags & PLAYER_TYPE_HARDCORE))
        return JS_TRUE;

    // The game changes roster entries on its own thread, and the party actions below rewrite the roster on this one:
    // finding the player, the checks and the action all happen in one hold of the game lock.
    for (int tries = 0; tries < 3 && WaitForGameReady(); tries++) {
        AutoCriticalRoom cRoom;
        if (!GameReady())
            continue;

        UnitAny* myUnit = D2CLIENT_GetPlayerUnit();
        RosterUnit* pUnit = FindPartyUnit(pParty);
        RosterUnit* mypUnit = NULL;

        for (RosterUnit* pScan = pUnit ? *p_D2CLIENT_PlayerUnitList : NULL; pScan; pScan = pScan->pNext) {
            if (pScan->dwUnitId == myUnit->dwUnitId) {
                mypUnit = pScan;
                break;
            }
        }

        // Leaving the party and the hostile actions halt the game when the player's own entry is missing.
        if (!pUnit || !mypUnit)
            return JS_TRUE;

        if (nMode == 2 && pUnit->wPartyId != 0xFFFF && mypUnit->wPartyId == pUnit->wPartyId)
            return JS_TRUE;

        // Leaving depends on the player's own party, whichever player still in the game was passed.
        if (nMode == 3) {
            if (mypUnit->wPartyId == 0xFFFF)
                return JS_TRUE;
            JS_SET_RVAL(cx, vp, JSVAL_TRUE);
            D2CLIENT_LeaveParty();
            return JS_TRUE;
        }

        if (pUnit->dwUnitId == myUnit->dwUnitId)
            return JS_TRUE;

        // The game ignores the mode here and acts on the target's party flags, halting on flag 1.
        if (nMode == 2 && pUnit->dwPartyFlags == 1)
            return JS_TRUE;

        if (nMode == 0)
            D2CLIENT_HostilePartyUnit(pUnit, 2);
        else if (nMode == 1)
            D2CLIENT_HostilePartyUnit(pUnit, 1);
        else if (nMode == 4)
            D2CLIENT_HostilePartyUnit(pUnit, 3);
        else if (nMode == 5)
            D2CLIENT_HostilePartyUnit(pUnit, 4);
        else
            D2CLIENT_ClickParty(pUnit, nMode);

        JS_SET_RVAL(cx, vp, JSVAL_TRUE);
        return JS_TRUE;
    }

    return JS_TRUE;
}

JSAPI_FUNC(my_useStatPoint) {
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    WORD stat = 0;
    int32 count = 1;
    JS_BeginRequest(cx);
    if (!JS_ConvertArguments(cx, argc, JS_ARGV(cx, vp), "c/u", &stat, &count)) {
        JS_EndRequest(cx);
        return JS_FALSE;
    }
    JS_EndRequest(cx);
    UseStatPoint(stat, count);
    JS_SET_RVAL(cx, vp, JSVAL_VOID);
    return JS_TRUE;
}

JSAPI_FUNC(my_useSkillPoint) {
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    WORD skill = 0;
    int32 count = 1;
    JS_BeginRequest(cx);
    if (!JS_ConvertArguments(cx, argc, JS_ARGV(cx, vp), "c/u", &skill, &count)) {
        JS_EndRequest(cx);
        return JS_FALSE;
    }
    JS_EndRequest(cx);
    UseSkillPoint(skill, count);
    JS_SET_RVAL(cx, vp, JSVAL_VOID);
    return JS_TRUE;
}

JSAPI_FUNC(my_getBaseStat) {
    JS_SET_RVAL(cx, vp, JSVAL_VOID);
    if (argc > 2) {
        char *szStatName = NULL, *szTableName = NULL;
        jsint nBaseStat = 0;
        jsint nClassId = 0;
        jsint nStat = -1;
        JS_BeginRequest(cx);
        if (JSVAL_IS_STRING(JS_ARGV(cx, vp)[0])) {
            szTableName = JS_EncodeStringToUTF8(cx, JS_ValueToString(cx, JS_ARGV(cx, vp)[0]));
            if (!szTableName) {
                JS_EndRequest(cx);
                THROW_ERROR(cx, "Invalid table value");
            }
        } else if (JSVAL_IS_NUMBER(JS_ARGV(cx, vp)[0]))
            JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[0], &nBaseStat);
        else {
            JS_EndRequest(cx);
            THROW_ERROR(cx, "Invalid table value");
        }

        JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[1], &nClassId);

        if (JSVAL_IS_STRING(JS_ARGV(cx, vp)[2])) {
            szStatName = JS_EncodeStringToUTF8(cx, JS_ValueToString(cx, JS_ARGV(cx, vp)[2]));
            if (!szStatName) {
                JS_EndRequest(cx);
                JS_free(cx, szTableName);
                THROW_ERROR(cx, "Invalid column value");
            }
        } else if (JSVAL_IS_NUMBER(JS_ARGV(cx, vp)[2]))
            JS_ValueToECMAInt32(cx, JS_ARGV(cx, vp)[2], &nStat);
        else {
            JS_EndRequest(cx);
            JS_free(cx, szTableName);
            THROW_ERROR(cx, "Invalid column value");
        }
        jsval rval = JSVAL_VOID;
        if (FillBaseStat(cx, &rval, nBaseStat, nClassId, nStat, szTableName, szStatName) == BASESTAT_ENGINE_FAILURE) {
            JS_EndRequest(cx);
            JS_free(cx, szTableName);
            JS_free(cx, szStatName);
            return JS_FALSE;
        }
        JS_SET_RVAL(cx, vp, rval);
        JS_EndRequest(cx);

        JS_free(cx, szTableName);
        JS_free(cx, szStatName);
    }

    return JS_TRUE;
}

JSAPI_FUNC(my_weaponSwitch) {
    JS_SET_RVAL(cx, vp, JSVAL_FALSE);

    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    jsint nParameter = NULL;
    if (argc > 0) {
        JS_BeginRequest(cx);
        if (JS_ValueToInt32(cx, JS_ARGV(cx, vp)[0], &nParameter) == JS_FALSE) {
            JS_EndRequest(cx);
            THROW_ERROR(cx, "Could not convert value");
        }
        JS_EndRequest(cx);
    }

    if (nParameter == NULL) {
        // don't perform a weapon switch if current gametype is classic
        BnetData* pData = (*p_D2LAUNCH_BnData);
        if (pData) {
            if (!(pData->nCharFlags & PLAYER_TYPE_EXPAC))
                return JS_TRUE;
        } else
            THROW_ERROR(cx, "Could not acquire BnData");

        BYTE aPacket[1];
        aPacket[0] = 0x60;
        D2NET_SendPacket(1, 1, aPacket);
        JS_SET_RVAL(cx, vp, JSVAL_TRUE);
    } else
        JS_SET_RVAL(cx, vp, INT_TO_JSVAL((*p_D2CLIENT_bWeapSwitch)));

    return JS_TRUE;
}

JSAPI_FUNC(my_transmute) {
    JS_SET_RVAL(cx, vp, JSVAL_NULL);
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    // Toggling the cube panel is game UI code (it sets the panel mode), which only the game thread may run unlocked,
    // and only while the game is ready (an area change may start while this waits for the lock).
    AutoCriticalRoom cRoom;
    if (!GameReady()) {
        JS_SET_RVAL(cx, vp, JSVAL_FALSE);
        return JS_TRUE;
    }
    bool cubeOn = !!D2CLIENT_GetUIState(UI_CUBE);
    if (!cubeOn)
        D2CLIENT_SetUIState(UI_CUBE, TRUE);

    D2CLIENT_Transmute();

    if (!cubeOn)
        D2CLIENT_SetUIState(UI_CUBE, FALSE);

    return JS_TRUE;
}

JSAPI_FUNC(my_getPlayerFlag) {
    JS_SET_RVAL(cx, vp, JSVAL_FALSE);
    if (argc != 3 || !JSVAL_IS_NUMBER(JS_ARGV(cx, vp)[0]) || !JSVAL_IS_NUMBER(JS_ARGV(cx, vp)[1]) || !JSVAL_IS_NUMBER(JS_ARGV(cx, vp)[2]))
        return JS_TRUE;

    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");
    
    uint32 nFirstUnitId = (uint32)-1;
    uint32 nSecondUnitId = (uint32)-1;
    uint32 nFlag = 0;
    JS_BeginRequest(cx);
    JS_ValueToECMAUint32(cx, JS_ARGV(cx, vp)[0], &nFirstUnitId);
    JS_ValueToECMAUint32(cx, JS_ARGV(cx, vp)[1], &nSecondUnitId);
    JS_ValueToECMAUint32(cx, JS_ARGV(cx, vp)[2], &nFlag);
    JS_EndRequest(cx);

    // The game's check walks the party roster, which lists every player wherever they are (their units exist only
    // near this one) and which the game frees as it leaves: so it runs under the game lock while the game is up. An
    // area change that starts while this waits for the lock is waited out rather than answered as "not flagged".
    for (int tries = 0; tries < 3 && WaitForGameReady(); tries++) {
        AutoCriticalRoom cRoom;
        if (GameReady()) {
            JS_SET_RVAL(cx, vp, BOOLEAN_TO_JSVAL(D2CLIENT_TestPvpFlag(nFirstUnitId, nSecondUnitId, nFlag) != 0));
            return JS_TRUE;
        }
    }
    JS_SET_RVAL(cx, vp, JSVAL_FALSE);
    return JS_TRUE;
}

JSAPI_FUNC(my_getMouseCoords) {
    bool nFlag = false, nReturn = false;

    jsval* argv = JS_ARGV(cx, vp);
    // An int flag counts by its value, as the boolean form does; any other type leaves the flag off.
    if (argc > 0 && (JSVAL_IS_INT(argv[0]) || JSVAL_IS_BOOLEAN(argv[0])))
        nFlag = JSVAL_IS_BOOLEAN(argv[0]) ? !!JSVAL_TO_BOOLEAN(argv[0]) : JSVAL_TO_INT(argv[0]) != 0;
    if (argc > 1 && (JSVAL_IS_INT(argv[1]) || JSVAL_IS_BOOLEAN(argv[1])))
        nReturn = JSVAL_IS_BOOLEAN(argv[1]) ? !!JSVAL_TO_BOOLEAN(argv[1]) : JSVAL_TO_INT(argv[1]) != 0;

    JSObject* pObj = NULL;

    POINT Coords = {*p_D2CLIENT_MouseX, *p_D2CLIENT_MouseY};

    if (nFlag) {
        Coords.x += *p_D2CLIENT_ViewportX;
        Coords.y += *p_D2CLIENT_ViewportY;

        D2COMMON_AbsScreenToMap(&Coords.x, &Coords.y);
    }

    jsval jsX = INT_TO_JSVAL(Coords.x);
    jsval jsY = INT_TO_JSVAL(Coords.y);

    if (nReturn) {
        pObj = BuildObject(cx, NULL);
        if (!pObj)
            THROW_ERROR(cx, "Could not build object");
        if (!JS_AddRoot(cx, &pObj))
            return JS_FALSE;
        if (!JS_SetProperty(cx, pObj, "x", &jsX) || !JS_SetProperty(cx, pObj, "y", &jsY)) {
            JS_RemoveRoot(cx, &pObj);
            return JS_FALSE;
        }
    } else {
        JS_BeginRequest(cx);
        pObj = JS_NewArrayObject(cx, 0, NULL);
        if (!pObj || !JS_AddRoot(cx, &pObj)) {
            JS_EndRequest(cx);
            return JS_FALSE;
        }
        if (!JS_SetElement(cx, pObj, 0, &jsX) || !JS_SetElement(cx, pObj, 1, &jsY)) {
            JS_RemoveRoot(cx, &pObj);
            JS_EndRequest(cx);
            return JS_FALSE;
        }
        JS_EndRequest(cx);
    }

    JS_SET_RVAL(cx, vp, OBJECT_TO_JSVAL(pObj));
    JS_RemoveRoot(cx, &pObj);
    return JS_TRUE;
}

JSAPI_FUNC(my_submitItem) {
    JS_SET_RVAL(cx, vp, JSVAL_NULL);
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    enum { SUBMIT_NONE, SUBMIT_ORIFICE, SUBMIT_TOWN } kind = SUBMIT_NONE;
    DWORD dwItemId = 0, dwPlayerId = 0, dwOrificeId = 0;
    {
        // The player's act, room chain, cursor item and orifice id change on the game thread: read them together under its
        // lock. The sends below stay outside it, so a gamepacketsent listener can still block them.
        AutoCriticalRoom cRoom;
        UnitAny* pPlayer = D2CLIENT_GetPlayerUnit();
        UnitAny* pItem = D2CLIENT_GetCursorItem();
        if (pItem && PlayerActLoaded()) {
            DWORD dwArea = GetPlayerAreaLocked();
            dwItemId = pItem->dwUnitId;
            dwPlayerId = pPlayer->dwUnitId;
            if (pPlayer->dwAct == 1) { // dwAct is 0-4, not 1-5
                if (dwArea && dwArea == pPlayer->pAct->pMisc->dwStaffTombLevel) {
                    kind = SUBMIT_ORIFICE;
                    dwOrificeId = *p_D2CLIENT_OrificeId;
                }
            } else if (pPlayer->dwAct == 0 || pPlayer->dwAct == 4) {
                if (*p_D2CLIENT_RecentInteractId && dwArea && D2COMMON_IsTownByLevelNo(dwArea))
                    kind = SUBMIT_TOWN;
            }
        }
    }

    if (kind == SUBMIT_ORIFICE) {
        *p_D2CLIENT_CursorItemMode = 3;
        BYTE aPacket[17] = {NULL};
        aPacket[0] = 0x44;
        *(DWORD*)&aPacket[1] = dwPlayerId;
        *(DWORD*)&aPacket[5] = dwOrificeId;
        *(DWORD*)&aPacket[9] = dwItemId;
        *(DWORD*)&aPacket[13] = 3;
        D2NET_SendPacket(17, 1, aPacket);
    } else if (kind == SUBMIT_TOWN)
        D2CLIENT_SubmitItem(dwItemId);
    JS_SET_RVAL(cx, vp, kind == SUBMIT_NONE ? JSVAL_FALSE : JSVAL_TRUE);
    return JS_TRUE;
}

JSAPI_FUNC(my_getIsTalkingNPC) {
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    JS_SET_RVAL(cx, vp, BOOLEAN_TO_JSVAL(IsScrollingText()));
    return JS_TRUE;
}

JSAPI_FUNC(my_getInteractedNPC) {
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    UnitAny* pNPC = D2CLIENT_GetCurrentInteractingNPC();
    if (!pNPC) {
        JS_SET_RVAL(cx, vp, JSVAL_FALSE);
        return JS_TRUE;
    }

    myUnit* pmyUnit = new myUnit;
    if (!pmyUnit)
        return JS_TRUE;

    char szName[256] = "";
    pmyUnit->_dwPrivateType = PRIVATE_UNIT;
    pmyUnit->dwClassId = pNPC->dwTxtFileNo;
    pmyUnit->dwMode = pNPC->dwMode;
    pmyUnit->dwType = pNPC->dwType;
    pmyUnit->dwUnitId = pNPC->dwUnitId;
    strcpy_s(pmyUnit->szName, sizeof(pmyUnit->szName), szName);

    JSObject* jsunit = BuildObject(cx, &unit_class, unit_methods, unit_props, pmyUnit);
    // BuildObject attaches the private only when it succeeds; a NULL is an engine failure (out of memory).
    if (!jsunit) {
        delete pmyUnit;
        return JS_FALSE;
    }

    JS_SET_RVAL(cx, vp, OBJECT_TO_JSVAL(jsunit));
    return JS_TRUE;
}

JSAPI_FUNC(my_takeScreenshot) {
    JS_SET_RVAL(cx, vp, JSVAL_VOID);
    Vars.bTakeScreenshot = true;

    return JS_TRUE;
}
JSAPI_FUNC(my_moveNPC) {
    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    if (!Vars.bEnableUnsupported) {
        THROW_WARNING(cx, vp, "moveNPC requires EnableUnsupported = true in d2bs.ini");
    }

    if (argc < 3)
        THROW_ERROR(cx, "Not enough parameters were passed to moveNPC!");

    JS_SET_RVAL(cx, vp, JSVAL_FALSE);
    jsval* argv = JS_ARGV(cx, vp);
    // Only a Unit object's private data is a myUnit; any other object or a primitive must be turned away before the read.
    myUnit* pNpc = JSVAL_IS_PRIMITIVE(argv[0]) ? NULL : GetUnitPrivate(cx, JSVAL_TO_OBJECT(argv[0]));

    if (!pNpc || pNpc->dwType != UNIT_MONSTER)
        THROW_ERROR(cx, "Invalid NPC passed to moveNPC!");

    uint32 dwX = 0, dwY = 0;
    if (!JS_ValueToECMAUint32(cx, argv[1], &dwX) || !JS_ValueToECMAUint32(cx, argv[2], &dwY))
        return JS_FALSE;

    if (!WaitForGameReady())
        THROW_WARNING(cx, vp, "Game not ready");

    BYTE aPacket[17];
    aPacket[0] = 0x59;
    *(DWORD*)&aPacket[1] = pNpc->dwType;
    *(DWORD*)&aPacket[5] = pNpc->dwUnitId;
    *(DWORD*)&aPacket[9] = dwX;
    *(DWORD*)&aPacket[13] = dwY;

    D2NET_SendPacket(sizeof(aPacket), 1, aPacket);
    JS_SET_RVAL(cx, vp, JSVAL_TRUE);
    return JS_TRUE;
}

JSAPI_FUNC(my_revealLevel) {
    // false = the game was not ready (menu, area or act load); nothing was revealed.
    JS_SET_RVAL(cx, vp, JSVAL_FALSE);

    BOOL bDrawPresets = false;
    if (argc == 1 && JSVAL_IS_BOOLEAN(JS_ARGV(cx, vp)[0]))
        bDrawPresets = !!JSVAL_TO_BOOLEAN(JS_ARGV(cx, vp)[0]);

    // The player's level is read and walked only under the game lock and only while the player's act is the loaded one:
    // an act change frees the old act before the player's pointer moves on, and a listener can hold this lock in between.
    AutoCriticalRoom cRoom;
    if (!PlayerActLoaded() || !GameReady())
        return JS_TRUE;

    UnitAny* pPlayer = D2CLIENT_GetPlayerUnit();
    Level* pLevel = pPlayer && pPlayer->pPath && pPlayer->pPath->pRoom1 && pPlayer->pPath->pRoom1->pRoom2
                        ? pPlayer->pPath->pRoom1->pRoom2->pLevel
                        : NULL;
    if (!pLevel)
        return JS_TRUE;

    for (Room2* pRoom2 = pLevel->pRoom2First; pRoom2; pRoom2 = pRoom2->pRoom2Next)
        RevealRoom(pRoom2, bDrawPresets);

    JS_SET_RVAL(cx, vp, JSVAL_TRUE);
    return JS_TRUE;
}
