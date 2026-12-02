/*
 * 大肥鱼植物大战僵尸 - Mod 逻辑（重写实现）
 * 纯新增文件，不改第三方原有文件之外的行为。
 */
#ifndef PVZP_FISHMOD_H
#define PVZP_FISHMOD_H

#include <string>
#include "../ConstEnums.h"

namespace Sexy { class Graphics; }

class Plant;

namespace FishMod
{
bool        IsModSeed(SeedType theSeedType);
bool        IsFishPlant(SeedType theSeedType);
bool        IsRiceSeed(SeedType theSeedType);
bool        IsRiceCooker(SeedType theSeedType);
std::string GetName(SeedType theSeedType);
std::string GetToolTip(SeedType theSeedType);
int         GetHealth(SeedType theSeedType);
int         GetCost(SeedType theSeedType);
int         GetRefreshTime(SeedType theSeedType);
int         GetSubclass(SeedType theSeedType);

void        PlantInit(Plant* thePlant);
void        Update(Plant* thePlant);
void        Draw(Plant* thePlant, Sexy::Graphics* g);
void        DrawSeedIcon(Sexy::Graphics* g, SeedType theSeedType, float thePosX, float thePosY);

// 白饭被种到鱼身上：给该鱼上 buff
void        OnRicePlanted(Plant* theTargetPlant);
}  // namespace FishMod

#endif  // PVZP_FISHMOD_H
