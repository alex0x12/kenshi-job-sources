// Проверка сборки: виртуальные вызовы пробы должны идти по тем слотам vtable, что указаны в KenshiLib.
// Только компилируется (cl /c /FA), не линкуется и не запускается.
// Порядок include как в пробе: заголовки KenshiLib к нему чувствительны.
#include <kenshi/GameWorld.h>
#include <kenshi/Character.h>
#include <kenshi/Inventory.h>
#include <kenshi/GameData.h>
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
    void vt_getInventory_0x160(Building* b, Inventory*& i) { i = b->getInventory(); }
    void vt_getSpecialFunction_0x2F0(Building* b, int& f) { f = b->getSpecialFunction(); }
    void vt_getFunctionStuff_0x2F8(Building* b, StorageBuilding*& s) { s = b->getFunctionStuff(); }
    void vt_getUseableStuff_0x300(Building* b, UseableStuff*& u) { u = b->getUseableStuff(); }
    void vt_getProductionItemData_0x550(StorageBuilding* b, GameData*& d) { d = b->getProductionItemData(); }
}
