#pragma once

#include "..\Map.h"

#include <list>
#include <map>
#include <set>

#include "D2Structs.h"
#include "D2Ptrs.h"
#include "D2Helpers.h"
#include "CriticalSections.h"
#include "D2Helpers.h"
namespace Mapping {

enum ExitType { Linkage = 1, Tile = 2 };

struct Exit {
  public:
    DWORD Target;
    Point Position;
    ExitType Type;
    DWORD TileId;

    Exit(Point location, DWORD levelId, ExitType type, DWORD tileId) : Target(levelId), Position(location), Type(type), TileId(tileId) {
    }
};

class ActMap;

typedef std::vector<Exit> ExitArray;
typedef std::list<Room2*> RoomList;
typedef std::list<Level*> LevelList;
typedef std::set<Point> PointSet;
typedef std::map<Room2*, PointSet> RoomPointSet;

class ActMap : public Map {
  public:
    enum CollisionFlag {
        None = 0x0000,
        BlockWalk = 0x0001,
        BlockLineOfSight = 0x0002,
        Wall = 0x0004,
        BlockPlayer = 0x0008,
        AlternateTile = 0x0010,
        Blank = 0x0020,
        Missile = 0x0040,
        Player = 0x0080,
        NPCLocation = 0x0100,
        Item = 0x0200,
        Object = 0x0400,
        ClosedDoor = 0x0800,
        NPCCollision = 0x1000,
        FriendlyNPC = 0x2000,
        Unknown = 0x4000,
        DeadBody = 0x8000, // also portal
        // ThickenedWall		= 0xfefe,
        Avoid = 0xffff,
        Special = 0xf000
    };

  private:
    friend class ScopedActMap;

    Act* act;
    const Level* level;
    int width, height;
    int posX, posY;
    Matrix<CollisionFlag> mapPoints;
    // Each map owns the rooms it loaded and its lookup caches, so one map's CleanUp never unloads or forgets another's;
    // the readers are const methods, hence mutable.
    mutable RoomPointSet avoidRoomPointSet;
    mutable RoomList RoomsAdded;
    mutable RoomList roomCache;
    mutable LevelList levelCache;

    // Level* cachedLevel;
    CRITICAL_SECTION* lock;

    void Build(void);

    static inline int GetLevelNo(Room2* room, DWORD tile) {
        return GetTileLevelNo(room, tile);
    }

    void ShrinkMap(void);

    bool EdgeIsWalkable(const Point& edgePoint, const Point& offsetPoint, bool abs) const;

    void FindRoomTileExits(Room2* room, ExitArray& exits) const;
    void FindRoomLinkageExits(ExitArray& exits) const;
    Point GetEdgeCenterPoint(const Point& currentPoint, const Point& edgeDirection) const;
    bool ExitExists(Point loc, ExitArray& exits) const;
    bool ExitExists(DWORD dwLevelNo, ExitArray& exits) const;
    bool isPointInRoom(const Room2* room, const Point& pt) const;
    bool isPointInLevel(const Level* level, const Point& pt) const;

    WORD getAvoidLayerPoint(Room2* room, const Point& pt) const;

    WORD getCollFromRoom(Room2* room, const Point& pt) const;

    ActMap(const Level* level);
    ~ActMap(void);

  public:
    void CleanUp(void) const;
    void AllowCritSpace(void) const;
    CriticalRoom* actCrit;
    void Dump(const char* file, const PointList& points) const;
    void DumpLevel(const char* file) const;

    Point AbsToRelative(const Point& point) const;
    Point RelativeToAbs(const Point& point) const;

    inline const Level* GetLevel(void) const {
        return level;
    }
    inline int GetWidth(void) const {
        return width;
    }
    inline int GetHeight(void) const {
        return height;
    }
    inline int GetPosX(void) const {
        return posX;
    }
    inline int GetPosY(void) const {
        return posY;
    }
    /* If these are backwards, it's not me. */
    inline int GetMaxX(void) const {
        return posX + height;
    }
    inline int GetMaxY(void) const {
        return posY + width;
    }

    int GetMapData(const Point& point, bool abs = true) const;
    bool IsValidPoint(const Point& point, bool abs = true) const;
    bool InActLevels(const Point& point, bool abs = true) const;

    void GetExits(ExitArray&) const;
    int SpaceGetData(const Point& point, bool abs) const;
    bool SpaceHasFlag(int flag, const Point& point, bool abs = true) const;
    int SpaceGetDataWide(const Point& point, bool abs) const;
    bool OneSpaceHasFlag(int flag, const Point& point, bool abs = true) const;
    bool PathHasFlag(int flag, const PointList& points, bool abs = true) const;

    bool SpaceIsWalkable(const Point& point, bool abs = true) const;
    bool SpaceIsWalkableForExit(const Point& point, bool abs = true) const;
    bool SpaceHasLineOfSight(const Point& point, bool abs = true) const;
    bool SpaceIsInvalid(const Point& point, bool abs = true) const;
    bool SpaceIsThickenedWall(const Point& point, bool abs = true) const;

    bool PathIsWalkable(const PointList& points, bool abs = true) const;
    bool PathHasLineOfSight(const PointList& points, bool abs = true) const;

    std::set<Point> PathingPointList;
};

// A map holds the game lock from construction until CleanUp, so each call owns its map through this holder, which
// cleans it up and deletes it on every return, on the thread that built it. The level is looked up and the map built
// under one hold of that lock: the game thread frees an act's levels only while it holds it.
class ScopedActMap {
  private:
    ActMap* map;

    ScopedActMap(const ScopedActMap&);
    ScopedActMap& operator=(const ScopedActMap&);

  public:
    // No map is built for a level outside the loaded act (GetLevel's checks): callers test ok() before any other use.
    explicit ScopedActMap(DWORD levelNo) : map(NULL) {
        AutoCriticalRoom cRoom;
        const Level* level = GetLevel(levelNo);
        if (level)
            map = new ActMap(level);
    }
    // Waits out a load first, and again when the level is missing while the game is busy under the lock (WaitForLevel).
    // The lookup's own hold ends here: the map holds its own, which the path search gives up during its callbacks.
    ScopedActMap(DWORD levelNo, GameWait& wait) : map(NULL) {
        AutoCriticalRoom* cRoom = NULL;
        const Level* level = WaitForLevel(levelNo, wait, cRoom);
        if (level)
            map = new ActMap(level);
        delete cRoom;
    }
    ~ScopedActMap() {
        if (map) {
            map->CleanUp();
            delete map;
        }
    }

    bool ok() const {
        return map != NULL;
    }
    ActMap* get() const {
        return map;
    }
    ActMap* operator->() const {
        return map;
    }
};
} // namespace Mapping