// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// Checks that virtual calls go through the vtable slots KenshiLib names (the number in each function name).
// Compiled only (cl /c /FA), never linked or run. Include order as in src/game.h: the headers are sensitive to it.
#include <kenshi/GameWorld.h>
#include <kenshi/Character.h>
#include <kenshi/Inventory.h>
#include <kenshi/GameData.h>
#include <kenshi/Item.h>
#include <kenshi/Building/Building.h>
#include <kenshi/Building/StorageBuilding.h>
#include <kenshi/Building/ProductionBuilding.h>
#include <string>

extern "C"
{
    void vt_getName_0x8(RootObjectBase* o, std::string& s) { s = o->getName(); }
    void vt_getGameData_0x18(RootObjectBase* o, GameData*& d) { d = o->getGameData(); }
    void vt_getPosition_0x40(RootObjectBase* o, Ogre::Vector3& v) { v = o->getPosition(); }
    void vt_getFaction_0x58(RootObjectBase* o, Faction*& f) { f = o->getFaction(); }
    void vt_getAABB_0xF0(RootObject* o, const Ogre::Aabb*& box) { box = &o->getAABB(); }
    void vt_getAABBOfBuilding_0xF0(Building* b, const Ogre::Aabb*& box) { box = &b->getAABB(); }
    void vt_getInventory_0x160(Building* b, Inventory*& i) { i = b->getInventory(); }
    void vt_getInventoryOfCharacter_0x160(Character* c, Inventory*& i) { i = c->getInventory(); }
    void vt_getInventoryOfBackpack_0x160(ContainerItem* c, Inventory*& i) { i = c->getInventory(); }
    void vt_getFunctionStuff_0x2F8(Building* b, StorageBuilding*& s) { s = b->getFunctionStuff(); }
    void vt_getProductionBuilding_0x3B0(Building* b, ProductionBuilding*& p) { p = b->getProductionBuilding(); }
    void vt_isDestroyed_0x330(Building* b, bool& r) { r = b->isDestroyed(); }
    void vt_canHaveSomeOfThese_0x4A0(StorageBuilding* b, GameData* d, bool& r) { r = b->canHaveSomeOfThese(d); }
    void vt_getItemsWeWantRidOf_0x548(StorageBuilding* b, lektor<GameData*>& out) { b->getItemsWeWantRidOf(out, false); }
    void vt_getProductionItemData_0x550(StorageBuilding* b, GameData*& d) { d = b->getProductionItemData(); }
    void vt_getNumConsumtionItems_0x588(StorageBuilding* b, int& n) { n = b->getNumConsumtionItems(); }
    void vt_getConsumtionItems_0x590(StorageBuilding* b, StorageBuilding::ConsumptionItem*& c) { c = b->getConsumtionItems(0); }
}
